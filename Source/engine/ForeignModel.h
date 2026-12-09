#pragma once

#include <memory>
#include <string>
#include <vector>

namespace engine {

// A captured amp in one of the community's real-time formats: the official
// NAM format (.nam -- WaveNet incl. A2, LSTM, ConvNet, via NeuralAmpModelerCore),
// GuitarML's format (Proteus/Chameleon/SmartAmpPro/NeuralPi/... -- a raw
// PyTorch state_dict dump for an LSTM+Dense pair) or AIDA-X's format (its own
// RTNeural-native "layers" JSON). GuitarML and AIDA-X share the same real-time
// engine, RTNeural, so one small interface covers all three.
//
// "Conditioned" GuitarML / AIDA-X models take one or more extra continuous
// inputs (knobs) next to the audio sample; see conditioningInputs().
class ForeignModel {
public:
    virtual ~ForeignModel() = default;

    // Message-thread only (does real work -- priming internal buffers,
    // for NAM models even running a real prewarm pass). Called once right
    // after loading, and again whenever the sample rate/block size
    // changes; also the way to clear internal (recurrent) state on a
    // transport stop/restart, since re-priming already implies that.
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;
    // Real-time-safe. in/out may NOT alias (NAM's / RTNeural's own two-pointer shape).
    virtual void process(const float* in, float* out, int numSamples) = 0;

    // The sample rate the model was trained at, which it should be run at
    // (a host at another rate resamples around it -- see StreamingResampler.h). 0 = not known / runs at any rate.
    virtual double nativeSampleRate() const { return 0.0; }

    // "Conditioned" GuitarML/AIDA-X models take extra knob inputs besides
    // the guitar signal (one model covering a whole range of settings). The
    // files don't say which input is which knob, so they only load when the
    // caller opts in (LoadOptions::allowConditioned) and then supplies the
    // values itself (AtiNAMatiC-Random shows them as generic knobs). 0 for every other model.
    virtual int conditioningInputs() const { return 0; }
    // One value per conditioning input (usually 0..1); default 0.5 each.
    // Not real-time safe -- set before processing.
    virtual void setConditioning(const std::vector<float>& /*values*/) {}
};

struct LoadOptions {
    // Accept conditioned GuitarML/AIDA-X models (see conditioningInputs()).
    bool allowConditioned = false;
};

enum class ForeignModelFormat { unknown, officialNam, guitarML, aidaX };

// Sniffs the file (extension first, then -- for ".json", which both
// GuitarML and AIDA-X use -- its actual top-level keys) to tell the three
// formats apart. Never throws.
ForeignModelFormat detectForeignModelFormat(const std::string& path);

// Loads `path` (any of the three formats, auto-detected). Returns null and
// fills `error` on any failure -- a missing file, a malformed/unrecognized
// JSON, a channel count other than 1, or a conditioned (input_size > 1)
// GuitarML/AIDA-X model (see the class comment above for why that last one
// is deliberately refused rather than guessed at). Never throws.
std::unique_ptr<ForeignModel> loadForeignModel(const std::string& path, std::string& error,
                                               const LoadOptions& options = {});

} // namespace engine
