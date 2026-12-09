// =============================================================================
//  PluginProcessor.h
//
//  Signal flow (per block, stereo after the input stage):
//    In → Gate → [Drive] → Tight HPF → Input Gain → Amp A ⟷ Amp B
//       → Body/Mids/Presence → Cab IR + Bright → Dry/Wet Mix
//       → [EQ → Mod → Delay → Reverb] → Output
//  [...] = FX pedals, gated by the ALL FX switch. The cab IR is bypassed in
//  Full Rig mode (captures that already include the cab).
//
//  Model and IR loading (randomize, undo, favourites, drag & drop) runs on a
//  background thread; the new rig is swapped in under a short output duck so
//  the change never clicks and the UI never freezes.
// =============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParamIDs.h"
#include "AmpModel.h"
#include "ModelBank.h"
#include "GenreProfile.h"
#include "Randomizer.h"
#include "SimpleEQ.h"
#include "SimpleGate.h"
#include "CabIR.h"
#include "FxBlocks.h"
#include "History.h"
#include "Favorites.h"
#include "Tone3000.h"
#include "OnlineRoller.h"
#include <optional>

class NAMRandomProcessor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::Timer,
                           private juce::Thread
{
public:
    NAMRandomProcessor();
    ~NAMRandomProcessor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }    // footswitch: note / program change / CC press = Randomize
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }   // delay + reverb tails
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ----- public API for the editor (message thread) -----
    juce::AudioProcessorValueTreeState apvts;
    /** The four user folders: amp-only captures, full-rig captures (cab
        baked in), cab IRs and space (reverb) IRs. */
    enum class Library { Amps, Rigs, IRs, Spaces };
    static constexpr int kNumLibraries = 4;
    const ModelBank& bank (Library l) const { return banks_[(size_t) l]; }
    /** Captures Randomize picks from in the current rig mode. */
    Library captureLibrary() const { return param (ParamIDs::fullRig) > 0.5f ? Library::Rigs : Library::Amps; }
    const AmpModel& ampA() const { return ampA_; }
    HistoryStack& history()  { return history_; }
    Favorites& favorites()   { return favorites_; }

    /** Online Random: TONE3000 account, and the state of the current fetch. */
    Tone3000& tone3000() noexcept { return tone3000_; }
    bool isFetchingOnline() const noexcept { return online_->isFetching(); }
    juce::String onlineStatus() const { return online_->status(); }

    /** Roll a new rig: capture(s), cab, tone and FX (as the switches allow). */
    void randomize();
    /** Re-roll a single FX pedal, leaving everything else alone. */
    void rerollFx (int block);
    void undo();
    void redo();

    /** Recall a snapshot saved earlier (sound parameters + model paths). */
    void restoreSnapshot (const juce::ValueTree& v, bool pushHistory);
    juce::ValueTree captureSnapshot() const;

    /** Drag & drop: load one model / IR file directly. */
    void loadAmpFile (const juce::File& f);
    void loadCabFile (const juce::File& f);

    /** Paths of the loaded rig. Message thread only. */
    juce::String currentAmpAPath, currentAmpBPath, currentCabPath, currentSpacePath;
    juce::String lastLoadError;          // empty when the last load succeeded

    bool isBusy() const noexcept { return busy_.load(); }
    /** True when the loaded amp produced invalid (NaN / Inf) output and was muted. */
    bool modelFault() const noexcept { return modelFault_.load(); }
    bool isScanning() const noexcept { return scanning_.load(); }
    /** Bumped whenever a new rig goes live (editor refreshes model knobs). */
    int rigVersion() const noexcept { return rigVersion_.load(); }
    /** Bumped on every randomize, from the UI, a shortcut or MIDI (editor flashes). */
    int rollCount() const noexcept { return rollCount_.load(); }
    /** Gain Auto Level applies (or would apply) to the current rig. */
    float autoLevelDb() const noexcept { return levelDb_.load(); }

    juce::File libraryDir (Library l) const { return libDir_[(size_t) l]; }
    /** Also remembered app-wide, so new instances and launches start with it. */
    void setLibraryDir (Library l, const juce::File& d);
    /** Forget a library and unload what it supplies (amps or cab). */
    void clearLibrary (Library l);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void parameterChanged (const juce::String&, float) override;
    void timerCallback() override;
    void run() override;   // loader thread

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    RollSettings rollSettings() const;
    void requestPatch (RigPatch p);
    void requestRescan();
    void applyParams (const RigPatch& p);
    void finishPatch (const RigPatch& p, bool okA, bool okB, bool okCab, bool okSpace, juce::String error, int generation);
    void updateLatency();
    void processChunk (juce::AudioBuffer<float>& buf, int nc);
    void handleMidi (const juce::MidiBuffer& midi) noexcept;
    void learnLevel (const juce::AudioBuffer<float>& buf, int nc, float inRms) noexcept;

    AmpModel ampA_, ampB_;
    std::array<ModelBank, kNumLibraries> banks_ { ModelBank (ModelBank::Kind::Amps), ModelBank (ModelBank::Kind::Amps),
                                                  ModelBank (ModelBank::Kind::IRs),  ModelBank (ModelBank::Kind::IRs) };
    Randomizer randomizer_;
    SimpleGate gate_;
    SimpleEQ eq_;
    CabIR cab_;
    DrivePedal drive_;
    EqPedal fxEq_;
    ModPedal mod_;
    DelayPedal delay_;
    ReverbPedal reverb_;
    std::array<BypassFader, FxBlocks::Count> fxFade_;
    BypassFader cabFade_;
    LatencyDelay alignA_, alignB_, alignDry_;
    HistoryStack history_;
    Favorites favorites_;
    Tone3000 tone3000_;
    std::unique_ptr<OnlineRoller> online_;   // reset first in the destructor

    std::array<juce::File, kNumLibraries> libDir_;

    juce::AudioBuffer<float> dryBuf_, ampBBuf_;
    juce::LinearSmoothedValue<float> inGain_, outGain_, wetMix_, ampMix_, duck_;
    int maxBlock_ { 0 };

    // Loader thread hand-off. pending_ / scan dirs are guarded by reqLock_.
    juce::CriticalSection reqLock_;
    std::optional<RigPatch> pending_;
    bool rescanPending_ { false };
    std::array<juce::File, kNumLibraries> scanDir_;
    std::atomic<int> generation_ { 0 };
    std::atomic<bool> busy_ { false }, scanning_ { false }, modelFault_ { false };
    std::atomic<float> duckTarget_ { 1.0f };
    std::atomic<int> rigVersion_ { 0 }, rollCount_ { 0 };

    // MIDI footswitch: the audio thread raises the flag, the timer randomizes.
    std::atomic<bool> midiRoll_ { false };
    std::array<bool, 128> ccHigh_ {};

    // Auto Level: after each new rig, a first estimate from the first 0.25 s
    // of playing is applied fast (it lands on the pick attack, so no audible
    // jump mid-phrase), then refined gently from 1.5 s of playing. Audio
    // thread owns the accumulators; the message thread only raises levelRelearn_.
    static constexpr float kLevelTargetDb = -20.0f;
    std::atomic<bool>  levelRelearn_ { false };
    std::atomic<float> levelDb_ { 0.0f };
    bool   levelLearning_ { false }, levelQuickDone_ { false };
    double levelPower_ { 0.0 };
    int    levelSamples_ { 0 }, levelQuickSamples_ { 0 }, levelFullSamples_ { 0 };
    float  levelGain_ { 1.0f }, levelCoef_ { 0.0f }, levelCoefFast_ { 0.0f }, levelCoefSlow_ { 0.0f };   // one-pole glide
    juce::AudioBuffer<float> workBuf_;
    juce::WeakReference<NAMRandomProcessor> weakThis_;

    // Debounced undo snapshots for knob tweaks / automation.
    std::atomic<bool> paramsDirty_ { false };
    std::atomic<bool> applyingPatch_ { false };
    int  quietTicks_ { 0 };

    JUCE_DECLARE_WEAK_REFERENCEABLE (NAMRandomProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NAMRandomProcessor)
};
