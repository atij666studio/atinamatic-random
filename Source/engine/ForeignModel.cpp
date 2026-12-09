#include "ForeignModel.h"
#include "Utf8Path.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

#include <nlohmann/json.hpp>
#include <iterator>

#include <RTNeural/RTNeural.h>

#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"

namespace engine {

namespace {
using nlohmann::json;

// -- Official NAM (.nam), via NeuralAmpModelerCore -------------------------
class NamForeignModel final : public ForeignModel {
public:
    explicit NamForeignModel(std::unique_ptr<nam::DSP> dsp) : dsp_(std::move(dsp)) {
        // Matches the official NeuralAmpModelerPlugin's default "Normalized"
        // output mode exactly (confirmed against its own source,
        // NeuralAmpModeler.cpp's _SetOutputGain()): different .nam models
        // are trained/exported at wildly different native loudnesses, and
        // a raw, uncompensated dsp_->process() call -- what this used to
        // do -- plays each one back at whatever level it happened to be
        // trained at, which is why auditioning real TONE3000 .nam captures
        // sounded far too quiet (and, with a quiet signal, any of the
        // model's own noise floor becomes proportionally more audible) --
        // not a bug in the model files themselves, a missing gain stage
        // here. HasLoudness() is false for a handful of older/hand-rolled
        // .nam exports -- those fall back to raw (gain 1.0), same as the
        // official plugin's own behavior when a model doesn't know its
        // loudness.
        if (dsp_->HasLoudness()) {
            constexpr double kTargetLoudnessDb = -18.0; // the official plugin's own constant, not a guess
            const double gainDb = kTargetLoudnessDb - dsp_->GetLoudness();
            outputGain_ = static_cast<float>(std::pow(10.0, gainDb / 20.0));
        }

        // "A2" (slimmable) WaveNets bundle a slim and a full variant: always
        // play the full one rather than whatever size the file loads at.
        if (auto* slimmable = dynamic_cast<nam::SlimmableModel*>(dsp_.get()))
            slimmable->SetSlimmableSize(1.0);
    }
    void prepare(double sampleRate, int maxBlockSize) override { dsp_->Reset(sampleRate, maxBlockSize); }
    void process(const float* in, float* out, int numSamples) override {
        // process() wants float**, not const -- nam::DSP never actually
        // writes through the input pointer (checked against its own
        // source), so this const_cast is safe, not just convenient.
        auto* inp = const_cast<float*>(in);
        dsp_->process(&inp, &out, numSamples);
        if (outputGain_ != 1.0f)
            for (int i = 0; i < numSamples; ++i)
                out[i] *= outputGain_;
    }

    // Official NAM models record their training rate; older files that
    // don't are 48 kHz, NAM's standard (the official plugin assumes the same).
    double nativeSampleRate() const override {
        const double rate = dsp_->GetExpectedSampleRate();
        return rate > 0.0 ? rate : 48000.0;
    }

private:
    std::unique_ptr<nam::DSP> dsp_;
    float outputGain_ = 1.0f;
};

std::unique_ptr<ForeignModel> loadNam(const std::string& path, std::string& error) {
    std::unique_ptr<nam::DSP> dsp;
    try {
        dsp = nam::get_dsp(utf8Path(path));
    } catch (const std::exception& e) {
        error = e.what();
        return nullptr;
    }
    if (dsp == nullptr) {
        error = "Failed to load (no error given)";
        return nullptr;
    }
    if (dsp->NumInputChannels() != 1 || dsp->NumOutputChannels() != 1) {
        error = "Only mono (1 in / 1 out) .nam models are supported -- got " + std::to_string(dsp->NumInputChannels()) +
                " in / " + std::to_string(dsp->NumOutputChannels()) + " out.";
        return nullptr;
    }
    return std::make_unique<NamForeignModel>(std::move(dsp));
}

// -- GuitarML and AIDA-X, both via RTNeural --------------------------------
// A dynamic (runtime-sized, not compile-time-templated) RTNeural::Model,
// plus the one behavior neither GuitarML's nor AIDA-X's own trained models
// bake into the graph itself: an optional dry-signal skip/residual add,
// controlled by a flag read out of the model file (GuitarML: "skip";
// AIDA-X: "in_skip" -- same idea, different key, confirmed by reading both
// projects' own real plugin code, not assumed/guessed).
class RTNeuralForeignModel final : public ForeignModel {
public:
    RTNeuralForeignModel(std::unique_ptr<RTNeural::Model<float>> model, bool skipConnection)
        : model_(std::move(model)), skipConnection_(skipConnection) {
        // forward() reads getInSize() values: the audio sample first, then
        // any conditioning inputs (conditioned models only -- see
        // ForeignModel::conditioningInputs()), which hold their values.
        frame_.assign(static_cast<size_t>(std::max(1, model_->getInSize())), 0.5f);
    }
    void prepare(double, int) override { model_->reset(); }
    void process(const float* in, float* out, int numSamples) override {
        for (int i = 0; i < numSamples; ++i) {
            frame_[0] = in[i];
            const float y = model_->forward(frame_.data());
            out[i] = skipConnection_ ? y + in[i] : y;
        }
    }
    int conditioningInputs() const override { return static_cast<int>(frame_.size()) - 1; }
    void setConditioning(const std::vector<float>& values) override {
        for (size_t i = 1; i < frame_.size(); ++i)
            frame_[i] = i - 1 < values.size() ? values[i - 1] : 0.5f;
    }

private:
    std::unique_ptr<RTNeural::Model<float>> model_;
    bool skipConnection_;
    std::vector<float> frame_;
};

std::unique_ptr<ForeignModel> loadAidaX(const json& modelJson, std::string& error, bool allowConditioned) {
    std::unique_ptr<RTNeural::Model<float>> model;
    try {
        model = RTNeural::json_parser::parseJson<float>(modelJson);
    } catch (const std::exception& e) {
        error = e.what();
        return nullptr;
    }
    if (model == nullptr) {
        error = "Failed to parse AIDA-X model JSON";
        return nullptr;
    }
    if (model->getInSize() != 1 && !allowConditioned) {
        error = "This is a conditioned AIDA-X model (in_shape has " + std::to_string(model->getInSize()) +
                " input(s)) -- only plain, unconditioned models (1 input) are supported here.";
        return nullptr;
    }
    // Absent -> 0/false, matching AIDA-X's own default (see its
    // aidadsp-plugin.cpp: `input_skip = model_json["in_skip"].is_number() ?
    // ... : 0`).
    bool skip = false;
    if (modelJson.contains("in_skip") && modelJson.at("in_skip").is_number())
        skip = modelJson.at("in_skip").get<int>() != 0;
    return std::make_unique<RTNeuralForeignModel>(std::move(model), skip);
}

// PyTorch stores an LSTM's two input-projection biases (input-hidden,
// hidden-hidden) separately; RTNeural's LSTM cell wants them pre-summed
// into one. Lifted directly from GuitarML/Proteus's own
// src/RTNeuralLSTM.cpp (set_weights()) -- this exact step is precisely the
// kind of "silently produces garbage, not a crash" mistake that is easy to
// make, so it's copied verbatim rather than re-derived.
std::vector<float> sumLstmBiases(const std::vector<float>& biasIh, const std::vector<float>& biasHh) {
    std::vector<float> out(biasHh);
    for (size_t i = 0; i < out.size() && i < biasIh.size(); ++i)
        out[i] += biasIh[i];
    return out;
}

// GuitarML/Proteus's own weight layout is the transpose of what RTNeural's
// setWVals()/setUVals() expect -- same source, same reasoning as the bias
// sum above.
std::vector<std::vector<float>> transpose2d(const std::vector<std::vector<float>>& x) {
    if (x.empty())
        return {};
    const auto outer = x.size();
    const auto inner = x.front().size();
    std::vector<std::vector<float>> y(inner, std::vector<float>(outer, 0.0f));
    for (size_t i = 0; i < outer; ++i)
        for (size_t j = 0; j < x[i].size(); ++j)
            y[j][i] = x[i][j];
    return y;
}

std::unique_ptr<ForeignModel> loadGuitarMl(const json& modelJson, std::string& error, bool allowConditioned) {
    try {
        const auto& modelData = modelJson.at("model_data");
        const int inputSize = modelData.at("input_size").get<int>();
        if (inputSize < 1 || (inputSize != 1 && !allowConditioned)) {
            error = "This is a conditioned GuitarML model (input_size=" + std::to_string(inputSize) +
                    ") -- only plain, unconditioned models (input_size=1) are supported here.";
            return nullptr;
        }
        const int hiddenSize = modelData.at("hidden_size").get<int>();
        const bool skip = modelData.value("skip", 1) != 0; // GuitarML's own reference loader treats this as always-on
                                                             // when the field is absent (its examples all have it set)

        const auto& stateDict = modelJson.at("state_dict");
        auto lstm = std::make_unique<RTNeural::LSTMLayer<float>>(inputSize, hiddenSize);
        lstm->setWVals(transpose2d(stateDict.at("rec.weight_ih_l0").get<std::vector<std::vector<float>>>()));
        lstm->setUVals(transpose2d(stateDict.at("rec.weight_hh_l0").get<std::vector<std::vector<float>>>()));
        lstm->setBVals(sumLstmBiases(stateDict.at("rec.bias_ih_l0").get<std::vector<float>>(),
                                      stateDict.at("rec.bias_hh_l0").get<std::vector<float>>()));

        auto dense = std::make_unique<RTNeural::Dense<float>>(hiddenSize, 1);
        dense->setWeights(stateDict.at("lin.weight").get<std::vector<std::vector<float>>>());
        const auto denseBias = stateDict.at("lin.bias").get<std::vector<float>>();
        dense->setBias(denseBias.data());

        auto model = std::make_unique<RTNeural::Model<float>>(inputSize);
        model->addLayer(lstm.release());
        model->addLayer(dense.release());
        return std::make_unique<RTNeuralForeignModel>(std::move(model), skip);
    } catch (const std::exception& e) {
        error = std::string("Malformed GuitarML model: ") + e.what();
        return nullptr;
    }
}

// Reads a model .json, tolerating the one mistake hand-edited community
// model files commonly have: a missing comma between two lines (e.g.
// `"description": ""` followed by `"esr": 0.02` -- a real AIDA-X download had
// exactly this, which a strict parser rejects outright even though the
// network data is intact). Strict parse first; only if that fails, a comma is
// inserted wherever a line ends with a complete value and the next line
// starts a new "key" -- safe, since JSON text can't contain a raw newline
// inside a string -- and it's parsed once more. Anything still invalid is
// rejected as before.
bool readJsonTolerant(const std::filesystem::path& path, json& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open())
        return false;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        out = json::parse(text);
        return true;
    } catch (const std::exception&) {
    }

    std::string repaired;
    repaired.reserve(text.size() + 64);
    char lastSignificant = 0; // last non-whitespace character written
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\n') {
            // next non-whitespace character after this newline
            size_t j = i + 1;
            while (j < text.size() && (text[j] == ' ' || text[j] == '\t' || text[j] == '\r' || text[j] == '\n'))
                ++j;
            const bool valueEnded = lastSignificant == '"' || lastSignificant == '}' || lastSignificant == ']' ||
                                    lastSignificant == 'e' || lastSignificant == 'l' ||
                                    (lastSignificant >= '0' && lastSignificant <= '9');
            if (valueEnded && j < text.size() && text[j] == '"')
                repaired += ',';
        }
        repaired += c;
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
            lastSignificant = c;
    }
    try {
        out = json::parse(repaired);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

} // namespace

ForeignModelFormat detectForeignModelFormat(const std::string& path) {
    const std::filesystem::path p = utf8Path(path);
    auto ext = p.extension().string();
    for (auto& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".nam")
        return ForeignModelFormat::officialNam;
    if (ext != ".json" && ext != ".aidax")   // .aidax = AIDA-X JSON under its own extension
        return ForeignModelFormat::unknown;

    json parsed;
    if (!readJsonTolerant(p, parsed))
        return ForeignModelFormat::unknown;
    if (!parsed.is_object())
        return ForeignModelFormat::unknown;
    if (parsed.contains("state_dict") && parsed.contains("model_data"))
        return ForeignModelFormat::guitarML;
    if (parsed.contains("in_shape") && parsed.contains("layers"))
        return ForeignModelFormat::aidaX;
    return ForeignModelFormat::unknown;
}

std::unique_ptr<ForeignModel> loadForeignModel(const std::string& path, std::string& error, const LoadOptions& options) {
    if (!std::filesystem::exists(utf8Path(path))) {
        error = "File not found: " + path;
        return nullptr;
    }
    const auto format = detectForeignModelFormat(path);
    switch (format) {
    case ForeignModelFormat::officialNam:
        return loadNam(path, error);
    case ForeignModelFormat::guitarML: {
        json parsed;
        if (!readJsonTolerant(utf8Path(path), parsed)) {
            error = "Couldn't read " + path;
            return nullptr;
        }
        return loadGuitarMl(parsed, error, options.allowConditioned);
    }
    case ForeignModelFormat::aidaX: {
        json parsed;
        if (!readJsonTolerant(utf8Path(path), parsed)) {
            error = "Couldn't read " + path;
            return nullptr;
        }
        return loadAidaX(parsed, error, options.allowConditioned);
    }
    case ForeignModelFormat::unknown:
    default:
        error = "Not a recognized model file (expected .nam, or a GuitarML/AIDA-X .json)";
        return nullptr;
    }
}

} // namespace engine
