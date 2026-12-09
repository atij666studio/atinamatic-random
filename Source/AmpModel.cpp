#include "AmpModel.h"

#include "engine/ForeignModel.h"
#include "engine/StreamingResampler.h"

namespace
{
    juce::String readHead (const juce::File& f, int bytes)
    {
        juce::FileInputStream in (f);
        if (! in.openedOk()) return {};
        juce::MemoryBlock head;
        in.readIntoMemoryBlock (head, bytes);
        return head.toString();
    }
}

// Everything one loaded model needs on the audio thread. Built and prepared
// off the audio thread, then published via AmpModel::active_.
struct AmpModel::Instance
{
    Format format = Format::None;
    std::unique_ptr<engine::ForeignModel> model;
    engine::RateMatchedRunner runner;
    std::vector<ParamInfo> params;
    double preparedRate = 0.0;
    int    preparedBlock = 0;

    std::vector<float> mono;          // host-rate mono mixdown
    std::vector<float> modelOut;      // ForeignModel in/out may not alias
    std::vector<float> conditioning;  // conditioned GuitarML / AIDA-X inputs


    void prepare (double sampleRate, int blockSize)
    {
        preparedRate = sampleRate; preparedBlock = blockSize;
        runner.prepare (sampleRate, model->nativeSampleRate(), blockSize);
        const int modelBlock = runner.maxModelBlock();
        model->prepare (runner.modelRate(), modelBlock);
        mono.assign ((size_t) blockSize, 0.0f);
        modelOut.assign ((size_t) modelBlock, 0.0f);
    }

    void applyParams (const std::array<std::atomic<float>, kMaxParams>& norm) noexcept
    {
        if (conditioning.empty()) return;
        const int n = juce::jmin ((int) conditioning.size(), kMaxParams);
        for (int i = 0; i < n; ++i)
            conditioning[(size_t) i] = norm[(size_t) i].load (std::memory_order_relaxed);
        model->setConditioning (conditioning);   // copies floats only
    }

    void run (float* io, int numSamples) noexcept
    {
        runner.process (io, numSamples, [this] (float* buf, int n)
        {
            model->process (buf, modelOut.data(), n);
            std::copy (modelOut.begin(), modelOut.begin() + n, buf);
        });
    }
};

AmpModel::AmpModel()
{
    for (auto& p : paramNorm_) p.store (0.5f, std::memory_order_relaxed);
}

AmpModel::~AmpModel()
{
    delete active_.exchange (nullptr);
}

juce::String AmpModel::formatName (Format f)
{
    switch (f)
    {
        case Format::Nam:           return "NAM";
        case Format::GuitarML:      return "GuitarML";
        case Format::AidaX:         return "AIDA-X";
        case Format::None:          break;
    }
    return {};
}

bool AmpModel::isModelFile (const juce::File& f)
{
    if (f.hasFileExtension (".nam")) return true;
    if (! f.hasFileExtension (".json;.aidax")) return false;
    // Cheap reject first: a library folder often holds plenty of unrelated
    // JSON (metadata, presets) and a full parse of each would be slow.
    const auto head = readHead (f, 4096);
    if (! (head.contains ("\"state_dict\"") || head.contains ("\"model_data\"")
           || head.contains ("\"in_shape\"") || head.contains ("\"layers\"")))
        return false;
    const auto fmt = engine::detectForeignModelFormat (f.getFullPathName().toStdString());
    return fmt == engine::ForeignModelFormat::guitarML || fmt == engine::ForeignModelFormat::aidaX;
}

void AmpModel::prepare (double sampleRate, int blockSize)
{
    const juce::ScopedLock sl (loadLock_);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    blockSize_  = blockSize  > 0   ? blockSize  : 512;
    if (auto* inst = active_.load (std::memory_order_acquire))
    {
        inst->prepare (sampleRate_, blockSize_);
        latency_.store (inst->runner.latencySamples(), std::memory_order_relaxed);
    }
}

bool AmpModel::stage (const juce::File& modelFile)
{
    const juce::ScopedLock sl (loadLock_);
    staged_.reset();
    stagedValid_ = false;
    juce::String error;

    auto inst = std::make_unique<Instance>();
    const auto path = modelFile.getFullPathName().toStdString();
    try
    {
        if (! modelFile.existsAsFile())
        {
            error = "file not found: " + modelFile.getFullPathName();
        }
        else
        {
            std::string err;
            engine::LoadOptions opts;
            opts.allowConditioned = true;   // inputs become generic knobs
            inst->model = engine::loadForeignModel (path, err, opts);
            if (inst->model == nullptr)
                error = err;
            else
            {
                switch (engine::detectForeignModelFormat (path))
                {
                    case engine::ForeignModelFormat::guitarML: inst->format = Format::GuitarML; break;
                    case engine::ForeignModelFormat::aidaX:    inst->format = Format::AidaX;    break;
                    default:                                   inst->format = Format::Nam;      break;
                }
                const int nCond = inst->model->conditioningInputs();
                inst->conditioning.assign ((size_t) nCond, 0.5f);
                for (int i = 0; i < nCond; ++i)
                    inst->params.push_back ({ "Knob " + juce::String (i + 1) });
            }
        }

        if (error.isEmpty())
        {
            inst->prepare (sampleRate_, blockSize_);
            // Warm up with silence so recurrent / convolution state settles
            // before the model is heard.
            std::vector<float> silence ((size_t) blockSize_, 0.0f);
            for (int i = 0; i < 8; ++i) inst->run (silence.data(), blockSize_);
        }
    }
    catch (const std::exception& e) { error = juce::String ("exception: ") + e.what(); }
    catch (...)                     { error = "unknown exception while loading model"; }

    const juce::ScopedLock il (infoLock_);
    error_ = error;
    if (error.isNotEmpty()) return false;
    staged_ = std::move (inst);
    stagedValid_ = true;
    return true;
}

void AmpModel::stageUnload()
{
    const juce::ScopedLock sl (loadLock_);
    staged_.reset();
    stagedValid_ = true;
}

void AmpModel::discardStaged()
{
    const juce::ScopedLock sl (loadLock_);
    staged_.reset();
    stagedValid_ = false;
}

void AmpModel::commitStaged()
{
    const juce::ScopedLock sl (loadLock_);
    if (! stagedValid_) return;
    stagedValid_ = false;
    auto next = std::move (staged_);
    if (next != nullptr && (next->preparedRate != sampleRate_ || next->preparedBlock != blockSize_))
        next->prepare (sampleRate_, blockSize_);   // host settings changed since staging
    latency_.store (next != nullptr ? next->runner.latencySamples() : 0, std::memory_order_relaxed);
    swapIn (std::move (next));
}

void AmpModel::swapIn (std::unique_ptr<Instance> next)
{
    std::unique_ptr<Instance> old;
    {
        const juce::ScopedLock il (infoLock_);
        old.reset (active_.exchange (next.release(), std::memory_order_seq_cst));
    }
    if (old == nullptr) return;

    // The audio thread raises inProcess_ *before* reading active_, so if it
    // is down here it can only ever see the new instance. If it is up, wait
    // for that block to finish (or the flag to drop) before freeing.
    if (inProcess_.load (std::memory_order_seq_cst))
    {
        const auto block = blocksDone_.load (std::memory_order_seq_cst);
        for (int ms = 0; ms < 2000; ++ms)
        {
            if (! inProcess_.load (std::memory_order_seq_cst) || blocksDone_.load (std::memory_order_seq_cst) != block)
            {
                old.reset();
                break;
            }
            juce::Thread::sleep (1);
        }
        if (old != nullptr) graveyard_.push_back (std::move (old));   // audio thread stuck: leak rather than crash
    }
}

juce::String AmpModel::lastError() const
{
    const juce::ScopedLock sl (infoLock_);
    return error_;
}

AmpModel::Format AmpModel::getFormat() const
{
    const juce::ScopedLock sl (infoLock_);
    auto* inst = active_.load (std::memory_order_acquire);
    return inst != nullptr ? inst->format : Format::None;
}

std::vector<AmpModel::ParamInfo> AmpModel::getParams() const
{
    const juce::ScopedLock sl (infoLock_);
    auto* inst = active_.load (std::memory_order_acquire);
    if (inst == nullptr) return {};
    auto p = inst->params;
    if ((int) p.size() > kMaxParams) p.resize ((size_t) kMaxParams);
    return p;
}

void AmpModel::setParamNormalised (int index, float zeroToOne) noexcept
{
    if (juce::isPositiveAndBelow (index, kMaxParams))
        paramNorm_[(size_t) index].store (juce::jlimit (0.0f, 1.0f, zeroToOne), std::memory_order_relaxed);
}

void AmpModel::process (juce::AudioBuffer<float>& buffer, int numChannels) noexcept
{
    inProcess_.store (true, std::memory_order_seq_cst);
    auto* inst = active_.load (std::memory_order_seq_cst);
    const int n = buffer.getNumSamples();
    const int nc = juce::jmin (numChannels, buffer.getNumChannels());

    if (inst != nullptr && n > 0 && nc > 0 && n <= (int) inst->mono.size())
    {
        inst->applyParams (paramNorm_);

        auto* mono = inst->mono.data();
        const float invN = 1.0f / (float) nc;
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int ch = 0; ch < nc; ++ch) s += buffer.getReadPointer (ch)[i];
            mono[i] = s * invN;
        }

        inst->run (mono, n);

        for (int ch = 0; ch < nc; ++ch) buffer.copyFrom (ch, 0, mono, n);
    }

    blocksDone_.fetch_add (1, std::memory_order_seq_cst);
    inProcess_.store (false, std::memory_order_seq_cst);
}
