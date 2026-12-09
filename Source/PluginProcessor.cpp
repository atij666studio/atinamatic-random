#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace
{
    juce::String fmtDb  (float db) { return (db >= 0.0f ? "+" : "") + juce::String (db, 1) + " dB"; }
    juce::String fmtPct (float v)  { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
    juce::String fmtHz  (float hz) { return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz"
                                                         : juce::String (hz / 1000.0f, 1) + " kHz"; }
    juce::String fmtMs  (float ms) { return juce::String (juce::roundToInt (ms)) + " ms"; }

    constexpr float kDuckMs = 30.0f;   // how long the output is held down while a new rig swaps in

    /** NaN / Inf anywhere in the block, or a level no real amp produces
        (> +60 dBFS: a diverging model)? NaN / Inf survive the `* 0` sum. */
    bool isBroken (const juce::AudioBuffer<float>& b, int nc)
    {
        float sum = 0.0f, peak = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            const auto* d = b.getReadPointer (c);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                sum += d[i] * 0.0f;
                peak = juce::jmax (peak, std::abs (d[i]));
            }
        }
        return ! std::isfinite (sum) || peak > 1000.0f;
    }

    /** Output protection: transparent up to -1 dBFS, then a soft knee that
        never exceeds 0 dBFS — a wild roll can't blast the speakers. */
    float safetyCeiling (float x)
    {
        constexpr float knee = 0.891f, room = 1.0f - knee;
        const float a = std::abs (x);
        return a <= knee ? x : std::copysign (knee + room * std::tanh ((a - knee) / room), x);
    }
}

//==============================================================================
APVTS::ParameterLayout NAMRandomProcessor::makeLayout()
{
    APVTS::ParameterLayout l;

    // All continuous parameters are 0..1; the text shows the real unit.
    auto knob = [] (const char* id, const juce::String& name, float def,
                    std::function<juce::String (float)> text, int version = 1)
    {
        auto attrs = juce::AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([text] (float v, int) { return text (v); });
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, version }, name,
                                                            juce::NormalisableRange<float> (0.0f, 1.0f, 0.0001f), def, attrs);
    };
    auto toggle = [] (const char* id, const juce::String& name, bool def, int version = 1)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, version }, name, def);
    };
    auto choice = [] (const char* id, const juce::String& name, const juce::StringArray& items, int def, int version = 1)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, version }, name, items, def);
    };
    auto toneDb = [] (float v) { return fmtDb (Maps::toneDb (v)); };

    using namespace ParamIDs;
    l.add (knob (chaos,     "Chaos",      0.35f, fmtPct));
    l.add (knob (gain,      "Gain",       0.50f, [] (float v) { return fmtDb (Maps::gainDb (v)); }));
    l.add (knob (tightness, "Tightness",  0.40f, [] (float v) { return fmtHz (Maps::tightHz (v)); }));
    l.add (knob (presence,  "Presence",   0.50f, toneDb));
    l.add (knob (body,      "Body",       0.50f, toneDb));
    l.add (knob (mids,      "Mids",       0.50f, toneDb));
    l.add (knob (gateThr,   "Gate",       0.30f, [] (float v) { return v <= 0.0005f ? juce::String ("Off") : fmtDb (Maps::gateDb (v)); }));
    l.add (knob (cabBright, "Cab Bright", 0.50f, toneDb));
    l.add (knob (mix,       "Mix",        1.00f, fmtPct));
    l.add (knob (output,    "Output",     0.75f, [] (float v) { return fmtDb (Maps::outputDb (v)); }));
    l.add (knob (ampMix,    "Amp Mix",    0.00f, [] (float v) { return v <= 0.0005f ? juce::String ("A") : "B " + fmtPct (v); }));

    l.add (choice (genre, "Genre", GenreProfiles::names(), 0));
    l.add (choice (dice,  "Dice",  { "Balanced", "Aggressive", "Experimental" }, 0));

    l.add (toggle (lockGain, "Lock Gain", false));
    l.add (toggle (lockEQ,   "Lock EQ",   false));
    l.add (toggle (lockCab,  "Lock Cab",  false));
    l.add (toggle (lockGate, "Lock Gate", false));

    // ----- v0.2 -----
    l.add (toggle (fullRig, "Full Rig", false, 3));
    l.add (toggle (allFx,   "All FX",   true,  3));
    l.add (toggle (online,  "Online Random", false, 3));
    l.add (toggle (lockFx,  "Lock FX",  false, 2));
    l.add (toggle (autoLevel, "Auto Level", true, 2));
    for (int k = 0; k < kNumModelKnobs; ++k)
        l.add (knob (modelKnob[(size_t) k], "Model Knob " + juce::String (k + 1), 0.5f, fmtPct, 2));

    l.add (toggle (drvOn, "Drive On", false, 2));
    l.add (choice (drvType, "Drive Type", FxBlocks::all()[FxBlocks::Drive].types(), 1, 2));
    l.add (knob (drvDrive, "Drive", 0.3f, fmtPct, 2));
    l.add (knob (drvTone,  "Drive Tone", 0.5f, fmtPct, 2));
    l.add (knob (drvLevel, "Drive Level", 0.67f, [] (float v) { return fmtDb (juce::jmap (v, -12.0f, 6.0f)); }, 2));

    l.add (toggle (modOn, "Mod On", false, 2));
    l.add (choice (modType, "Mod Type", FxBlocks::all()[FxBlocks::Mod].types(), 0, 2));
    l.add (knob (modRate,  "Mod Rate",  0.4f, [] (float v) { return juce::String (Maps::modRateHz (v), 2) + " Hz"; }, 2));
    l.add (knob (modDepth, "Mod Depth", 0.5f, fmtPct, 2));
    l.add (knob (modMix,   "Mod Mix",   0.5f, fmtPct, 2));

    l.add (toggle (dlyOn, "Delay On", false, 2));
    l.add (choice (dlyType, "Delay Type", FxBlocks::all()[FxBlocks::Delay].types(), 0, 2));
    l.add (knob (dlyTime,     "Delay Time",     0.5f, [] (float v) { return fmtMs (Maps::dlyTimeMs (v)); }, 2));
    l.add (knob (dlyFeedback, "Delay Feedback", 0.3f, [] (float v) { return fmtPct (Maps::dlyFeedback (v)); }, 2));
    l.add (knob (dlyMix,      "Delay Mix",      0.2f, fmtPct, 2));

    l.add (toggle (revOn, "Reverb On", false, 2));
    l.add (choice (revType, "Reverb Type", FxBlocks::all()[FxBlocks::Reverb].types(), 0, 3));
    l.add (knob (revSize, "Reverb Size", 0.4f, fmtPct, 2));
    l.add (knob (revTone, "Reverb Tone", 0.5f, fmtPct, 2));
    l.add (knob (revMix,  "Reverb Mix",  0.2f, fmtPct, 2));

    l.add (toggle (eqOn, "EQ On", false, 2));
    l.add (knob (eqLow,     "EQ Low Cut",  0.2f, [] (float v) { return fmtHz (Maps::eqLowHz (v)); }, 2));
    l.add (knob (eqMidFreq, "EQ Mid Freq", 0.5f, [] (float v) { return fmtHz (Maps::eqMidHz (v)); }, 2));
    l.add (knob (eqMidGain, "EQ Mid Gain", 0.5f, [] (float v) { return fmtDb (Maps::eqMidDb (v)); }, 2));
    l.add (knob (eqHigh,    "EQ High Cut", 0.8f, [] (float v) { return fmtHz (Maps::eqHighHz (v)); }, 2));

    return l;
}

namespace
{
    /** App-wide preferences shared by every instance and the standalone. */
    std::unique_ptr<juce::PropertiesFile> openPrefs()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "preferences";
        o.folderName      = "AtiNAMatiC-Random";
        o.filenameSuffix  = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = -1;      // only on explicit save
        o.processLock = nullptr;
        return std::make_unique<juce::PropertiesFile> (o);
    }

    // Key of each library folder in the preferences and in saved sessions.
    const char* libraryKey (int l)
    {
        static constexpr const char* keys[] { "ampLibDir", "rigLibDir", "cabLibDir", "spaceLibDir" };
        return keys[l];
    }

    void rememberPref (const juce::String& key, const juce::File& dir)
    {
        auto prefs = openPrefs();
        prefs->setValue (key, dir.getFullPathName());
        prefs->saveIfNeeded();
    }
}

//==============================================================================
NAMRandomProcessor::NAMRandomProcessor()
  : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
    juce::Thread ("AtiNAMatiC-Random loader"),
    apvts (*this, nullptr, "PARAMS", makeLayout())
{
    weakThis_ = this;
    for (const auto& id : ParamIDs::soundIds())
        apvts.addParameterListener (id, this);

    // Start from the folders last picked in any instance; a saved session
    // (setStateInformation) still overrides them with its own.
    const auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    auto prefs = openPrefs();
    const juce::File defaults[] { docs.getChildFile ("#NAM"), {}, docs.getChildFile ("AtiNAMatiC-Random").getChildFile ("IRs"), {} };
    for (int l = 0; l < kNumLibraries; ++l)
        libDir_[(size_t) l] = juce::File (prefs->getValue (libraryKey (l), defaults[l].getFullPathName()));

    online_ = std::make_unique<OnlineRoller> (tone3000_, [this] (RigPatch p) { requestPatch (std::move (p)); });

    history_.push (captureSnapshot());
    startThread();
    requestRescan();     // scans in the background: never blocks the host while loading the plugin
    startTimerHz (10);
}

NAMRandomProcessor::~NAMRandomProcessor()
{
    stopTimer();
    online_.reset();   // may still hand patches to the loader below
    signalThreadShouldExit();
    notify();
    stopThread (10000);
    for (const auto& id : ParamIDs::soundIds())
        apvts.removeParameterListener (id, this);
}

bool NAMRandomProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in  = l.getMainInputChannelSet();
    const auto out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    if (out != mono && out != stereo) return false;
    if (in != mono && in != stereo)   return false;
    return ! (in == stereo && out == mono);   // mono→mono, mono→stereo, stereo→stereo
}

void NAMRandomProcessor::prepareToPlay (double sr, int maxBlock)
{
    maxBlock_ = juce::jmax (1, maxBlock);
    ampA_.prepare (sr, maxBlock_);
    ampB_.prepare (sr, maxBlock_);
    gate_.prepare (sr);
    eq_.prepare (sr);
    cab_.prepare (sr, maxBlock_, 2);
    drive_.prepare (sr);
    fxEq_.prepare (sr);
    mod_.prepare (sr, maxBlock_);
    delay_.prepare (sr, maxBlock_);
    reverb_.prepare (sr, maxBlock_);
    for (auto& f : fxFade_) f.prepare (sr, maxBlock_);
    cabFade_.prepare (sr, maxBlock_);
    for (auto* d : { &alignA_, &alignB_, &alignDry_ }) d->prepare (maxBlock_);

    workBuf_.setSize (2, maxBlock_);
    dryBuf_ .setSize (2, maxBlock_);
    ampBBuf_.setSize (2, maxBlock_);

    for (auto* s : { &inGain_, &outGain_, &wetMix_, &ampMix_ }) s->reset (sr, 0.02);
    inGain_ .setCurrentAndTargetValue (juce::Decibels::decibelsToGain (Maps::gainDb (param (ParamIDs::gain))));
    outGain_.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (Maps::outputDb (param (ParamIDs::output))));
    wetMix_ .setCurrentAndTargetValue (param (ParamIDs::mix));
    ampMix_ .setCurrentAndTargetValue (param (ParamIDs::ampMix));
    levelGain_ = param (ParamIDs::autoLevel) > 0.5f ? juce::Decibels::decibelsToGain (levelDb_.load()) : 1.0f;
    levelCoefFast_ = 1.0f - (float) std::exp (-1.0 / (0.03 * sr));
    levelCoefSlow_ = 1.0f - (float) std::exp (-1.0 / (1.0 * sr));
    levelCoef_ = levelCoefFast_;
    levelQuickSamples_ = (int) (0.25 * sr);
    levelFullSamples_  = (int) (1.5 * sr);
    duck_.reset (sr, kDuckMs * 0.4 * 0.001);
    duck_.setCurrentAndTargetValue (duckTarget_.load());

    updateLatency();
}

void NAMRandomProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    handleMidi (midi);
    const int n      = buffer.getNumSamples();
    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (n == 0 || numOut == 0 || maxBlock_ == 0) return;

    // Everything inside runs in stereo on a work buffer, in chunks no longer
    // than the prepared block size (some hosts exceed it).
    for (int start = 0; start < n; start += maxBlock_)
    {
        const int len = juce::jmin (maxBlock_, n - start);
        for (int c = 0; c < 2; ++c)
        {
            if (numIn == 0) workBuf_.clear (c, 0, len);
            else            workBuf_.copyFrom (c, 0, buffer, juce::jmin (c, numIn - 1), start, len);
        }

        juce::AudioBuffer<float> view (workBuf_.getArrayOfWritePointers(), 2, len);
        processChunk (view, 2);

        if (numOut == 1)
        {
            buffer.copyFrom  (0, start, view, 0, 0, len);
            buffer.addFrom   (0, start, view, 1, 0, len);
            buffer.applyGain (0, start, len, 0.5f);
        }
        else
        {
            for (int c = 0; c < 2; ++c) buffer.copyFrom (c, start, view, c, 0, len);
        }
    }
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

void NAMRandomProcessor::processChunk (juce::AudioBuffer<float>& buf, int nc)
{
    using namespace ParamIDs;
    const int n = buf.getNumSamples();
    const bool fx = param (allFx) > 0.5f;
    auto on = [&] (int block) { return fx && param (FxBlocks::all()[(size_t) block].onId) > 0.5f; };

    for (int c = 0; c < nc; ++c) dryBuf_.copyFrom (c, 0, buf, c, 0, n);
    const float inRms = buf.getRMSLevel (0, 0, n);

    // ----- Pre-amp: gate → drive pedal → tightness HPF → input gain -----
    gate_.setThreshold01 (param (gateThr));
    gate_.process (buf, nc);

    fxFade_[FxBlocks::Drive].process (buf, nc, on (FxBlocks::Drive), [&] (auto& b)
    {
        drive_.set ((int) param (drvType), param (drvDrive), param (drvTone), param (drvLevel));
        drive_.process (b, nc);
    }, [&] { drive_.reset(); });

    eq_.setTightness01 (param (tightness));
    eq_.processPre (buf, nc);
    inGain_.setTargetValue (juce::Decibels::decibelsToGain (Maps::gainDb (param (gain))));
    inGain_.applyGain (buf, n);

    // ----- Amps A ⟷ B, lined up if their resampling latencies differ -----
    for (int k = 0; k < kNumModelKnobs; ++k)
    {
        const float v = param (modelKnob[(size_t) k]);
        ampA_.setParamNormalised (k, v);
        ampB_.setParamNormalised (k, v);
    }
    const bool bLoaded = ampB_.isLoaded();
    const int latA = ampA_.getLatencySamples();
    const int latB = bLoaded ? ampB_.getLatencySamples() : 0;
    const int lat  = juce::jmax (latA, latB);

    ampMix_.setTargetValue (param (ampMix));
    const bool useB = bLoaded && (ampMix_.getTargetValue() > 0.001f || ampMix_.isSmoothing());
    if (useB)
        for (int c = 0; c < nc; ++c) ampBBuf_.copyFrom (c, 0, buf, c, 0, n);

    ampA_.process (buf, nc);
    alignA_.setDelay (lat - latA);
    alignA_.process (buf, nc);

    if (useB)
    {
        juce::AudioBuffer<float> bView (ampBBuf_.getArrayOfWritePointers(), nc, n);
        ampB_.process (bView, nc);
        alignB_.setDelay (lat - latB);
        alignB_.process (bView, nc);
        float* a[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };
        for (int i = 0; i < n; ++i)
        {
            const float m = ampMix_.getNextValue();
            for (int c = 0; c < nc; ++c) a[c][i] += (bView.getSample (c, i) - a[c][i]) * m;
        }
    }
    else
    {
        ampMix_.skip (n);
    }

    // A broken / diverging capture must never poison the filters, cab or
    // reverb after it: mute it until another amp is loaded.
    if (modelFault_.load (std::memory_order_relaxed) || isBroken (buf, nc))
    {
        buf.clear();
        modelFault_ = true;
    }

    // ----- Post EQ + cab -----
    eq_.setBody01     (param (body));
    eq_.setMids01     (param (mids));
    eq_.setPresence01 (param (presence));
    eq_.processPost (buf, nc);
    // Full Rig captures carry their own cab, so the IR loader steps aside.
    cabFade_.process (buf, nc, param (fullRig) < 0.5f, [&] (auto& b)
    {
        cab_.setBrightness01 (param (cabBright));
        cab_.process (b, nc);
    }, [] {});

    // ----- Parallel dry blend (dry delayed to match the amp) -----
    {
        juce::AudioBuffer<float> dView (dryBuf_.getArrayOfWritePointers(), nc, n);
        alignDry_.setDelay (lat);
        alignDry_.process (dView, nc);
        wetMix_.setTargetValue (param (mix));
        if (wetMix_.isSmoothing() || wetMix_.getTargetValue() < 1.0f)
        {
            for (int i = 0; i < n; ++i)
            {
                const float w = wetMix_.getNextValue();
                for (int c = 0; c < nc; ++c)
                    buf.setSample (c, i, buf.getSample (c, i) * w + dView.getSample (c, i) * (1.0f - w));
            }
        }
    }

    // ----- Post FX: EQ → Mod → Delay → Reverb -----
    fxFade_[FxBlocks::EQ].process (buf, nc, on (FxBlocks::EQ), [&] (auto& b)
    {
        fxEq_.set (param (eqLow), param (eqMidFreq), param (eqMidGain), param (eqHigh));
        fxEq_.process (b, nc);
    }, [&] { fxEq_.reset(); });

    fxFade_[FxBlocks::Mod].process (buf, nc, on (FxBlocks::Mod), [&] (auto& b)
    {
        mod_.set ((int) param (modType), param (modRate), param (modDepth), param (modMix));
        mod_.process (b, nc);
    }, [&] { mod_.reset(); });

    fxFade_[FxBlocks::Delay].process (buf, nc, on (FxBlocks::Delay), [&] (auto& b)
    {
        delay_.set ((int) param (dlyType), param (dlyTime), param (dlyFeedback), param (dlyMix));
        delay_.process (b, nc);
    }, [&] { delay_.reset(); });

    fxFade_[FxBlocks::Reverb].process (buf, nc, on (FxBlocks::Reverb), [&] (auto& b)
    {
        reverb_.set ((int) param (revType), param (revSize), param (revTone), param (revMix));
        reverb_.process (b, nc);
    }, [&] { reverb_.reset(); });

    // ----- Output trim × rig-swap duck → safety ceiling -----
    if (isBroken (buf, nc))   // never hand NaN to the host; clear whatever FX blew up
    {
        buf.clear();
        drive_.reset(); fxEq_.reset(); mod_.reset(); delay_.reset(); reverb_.reset();
    }
    learnLevel (buf, nc, inRms);
    const float levelTarget = param (autoLevel) > 0.5f ? juce::Decibels::decibelsToGain (levelDb_.load (std::memory_order_relaxed)) : 1.0f;
    outGain_.setTargetValue (juce::Decibels::decibelsToGain (Maps::outputDb (param (output))));
    duck_.setTargetValue (duckTarget_.load (std::memory_order_relaxed));
    for (int i = 0; i < n; ++i)
    {
        levelGain_ += (levelTarget - levelGain_) * levelCoef_;
        const float g = outGain_.getNextValue() * levelGain_ * duck_.getNextValue();
        for (int c = 0; c < nc; ++c)
        {
            auto* d = buf.getWritePointer (c);
            d[i] = safetyCeiling (d[i] * g);
        }
    }
}

void NAMRandomProcessor::learnLevel (const juce::AudioBuffer<float>& buf, int nc, float inRms) noexcept
{
    if (levelRelearn_.exchange (false, std::memory_order_relaxed))
    {
        levelLearning_ = true;
        levelQuickDone_ = false;
        levelPower_ = 0.0;
        levelSamples_ = 0;
        levelCoef_ = levelCoefFast_;
    }
    // Strings actually being played (well above a DI's noise / hum floor).
    if (! levelLearning_ || inRms < juce::Decibels::decibelsToGain (-45.0f)) return;

    const int n = buf.getNumSamples();
    for (int c = 0; c < nc; ++c)
    {
        const float r = buf.getRMSLevel (c, 0, n);
        levelPower_ += (double) r * r * n / nc;
    }
    levelSamples_ += n;

    const bool quick = ! levelQuickDone_ && levelSamples_ >= levelQuickSamples_;
    const bool full  = levelSamples_ >= levelFullSamples_;
    if (! quick && ! full) return;

    if (levelPower_ <= 1.0e-12 * levelSamples_) { levelLearning_ = false; return; }   // silent rig (no amp loaded): keep the last gain
    const float wanted = juce::jlimit (-18.0f, 12.0f, kLevelTargetDb - (float) (10.0 * std::log10 (levelPower_ / levelSamples_)));

    if (quick)
    {
        levelQuickDone_ = true;
        levelDb_.store (wanted, std::memory_order_relaxed);   // fast glide, on the first notes
    }
    else
    {
        levelLearning_ = false;
        levelCoef_ = levelCoefSlow_;                          // the refinement is gentle
        if (std::abs (wanted - levelDb_.load (std::memory_order_relaxed)) > 1.0f)
            levelDb_.store (wanted, std::memory_order_relaxed);
    }
}

void NAMRandomProcessor::handleMidi (const juce::MidiBuffer& midi) noexcept
{
    // Any note, program change or CC press (rising past 64) rolls a new rig,
    // so a plain MIDI footswitch works without setup.
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn() || m.isProgramChange())
            midiRoll_ = true;
        else if (m.isController())
        {
            auto& high = ccHigh_[(size_t) m.getControllerNumber()];
            const bool now = m.getControllerValue() >= 64;
            if (now && ! high) midiRoll_ = true;
            high = now;
        }
    }
}

void NAMRandomProcessor::setLibraryDir (Library l, const juce::File& d)
{
    libDir_[(size_t) l] = d;
    rememberPref (libraryKey ((int) l), d);
    requestRescan();
}

//==============================================================================
juce::AudioProcessorEditor* NAMRandomProcessor::createEditor()
{
    return new NAMRandomEditor (*this);
}

RollSettings NAMRandomProcessor::rollSettings() const
{
    using namespace ParamIDs;
    RollSettings s;
    s.genre    = &GenreProfiles::byIndex ((int) param (genre));
    s.chaos    = param (chaos);
    s.dice     = (DiceMode) (int) param (dice);
    s.lockGain = param (lockGain) > 0.5f;
    s.lockEQ   = param (lockEQ)   > 0.5f;
    s.lockCab  = param (lockCab)  > 0.5f;
    s.lockGate = param (lockGate) > 0.5f;
    s.rollCab  = param (fullRig) < 0.5f;
    s.rollFx   = param (allFx) > 0.5f && param (lockFx) < 0.5f;
    s.onlineSpaces = param (online) > 0.5f && tone3000_.isSignedIn();
    return s;
}

void NAMRandomProcessor::randomize()
{
    ++rollCount_;
    const auto s = rollSettings();
    auto patch = randomizer_.roll (apvts, bank (captureLibrary()), bank (Library::IRs), bank (Library::Spaces), s);

    // Online Random: the local roll keeps its tone / FX settings, TONE3000
    // supplies the capture, cab and space. Local files stay as the fallback.
    const bool wantAmp = ! s.lockGain, wantCab = s.rollCab && ! s.lockCab, wantSpace = Randomizer::wantsSpace (patch);
    if (s.onlineSpaces && (wantAmp || wantCab || wantSpace))
    {
        online_->request ({ std::move (patch), s.genre, s.chaos, ! s.rollCab, wantAmp, wantCab, wantSpace });
        return;
    }
    requestPatch (std::move (patch));
}

void NAMRandomProcessor::rerollFx (int block)
{
    auto p = randomizer_.rollOneFx (rollSettings(), block, bank (Library::Spaces));
    if (p.setSpace) { requestPatch (std::move (p)); return; }   // a new Space IR to load
    // Parameters only — nothing to load, so apply straight away.
    applyParams (p);
    history_.push (captureSnapshot());
}

void NAMRandomProcessor::undo()
{
    if (history_.canUndo()) restoreSnapshot (history_.undo(), false);
}

void NAMRandomProcessor::redo()
{
    if (history_.canRedo()) restoreSnapshot (history_.redo(), false);
}

void NAMRandomProcessor::loadAmpFile (const juce::File& f)
{
    RigPatch p;
    p.setAmps = true;
    p.ampA = f;
    p.set (ParamIDs::ampMix, 0.0f);
    requestPatch (std::move (p));
}

void NAMRandomProcessor::loadCabFile (const juce::File& f)
{
    RigPatch p;
    p.setCab = true;
    p.cab = f;
    requestPatch (std::move (p));
}

void NAMRandomProcessor::clearLibrary (Library l)
{
    setLibraryDir (l, {});
    // Unload only if what's playing came from this library's kind.
    if (l == Library::IRs || l == Library::Spaces || l == captureLibrary())
    {
        RigPatch p;
        (l == Library::IRs ? p.setCab : l == Library::Spaces ? p.setSpace : p.setAmps) = true;
        requestPatch (std::move (p));
    }
}

//==============================================================================
//  Background loading
//==============================================================================
void NAMRandomProcessor::requestPatch (RigPatch p)
{
    {
        const juce::ScopedLock sl (reqLock_);
        pending_ = std::move (p);
        ++generation_;
    }
    busy_ = true;
    notify();
}

void NAMRandomProcessor::requestRescan()
{
    {
        const juce::ScopedLock sl (reqLock_);
        rescanPending_ = true;
        scanDir_ = libDir_;
    }
    scanning_ = true;
    notify();
}

void NAMRandomProcessor::run()
{
    while (! threadShouldExit())
    {
        wait (-1);

        // Drain everything requested while we were busy; only the newest
        // patch matters, older ones are simply replaced.
        while (! threadShouldExit())
        {
            bool doScan = false;
            std::array<juce::File, kNumLibraries> dirs;
            std::optional<RigPatch> job;
            int gen = 0;
            {
                const juce::ScopedLock sl (reqLock_);
                if (rescanPending_)
                {
                    doScan = true;
                    rescanPending_ = false;
                    dirs = scanDir_;
                }
                else if (pending_.has_value())
                {
                    job = std::move (pending_);
                    pending_.reset();
                }
                gen = generation_.load();
            }

            if (doScan)
            {
                for (int l = 0; l < kNumLibraries; ++l) banks_[(size_t) l].scan (dirs[(size_t) l]);
                bool more;
                { const juce::ScopedLock sl (reqLock_); more = rescanPending_; }
                if (! more) scanning_ = false;
                continue;
            }
            if (! job.has_value()) break;

            // 1) Build + warm up the new amps while the old rig keeps playing.
            bool okA = true, okB = true, okCab = true, okSpace = true;
            juce::String error;
            if (job->setAmps)
            {
                auto stage = [&] (AmpModel& amp, const juce::File& f)
                {
                    if (f == juce::File()) { amp.stageUnload(); return true; }
                    const bool ok = amp.stage (f);
                    if (! ok) error = f.getFileName() + ": " + amp.lastError();
                    return ok;
                };
                okA = stage (ampA_, job->ampA);
                okB = stage (ampB_, job->ampB);
            }

            if (gen != generation_.load())   // superseded while loading
            {
                ampA_.discardStaged();
                ampB_.discardStaged();
                continue;
            }

            // 2) Duck the output, swap everything in, then hand the parameter
            //    changes to the message thread, which lifts the duck.
            duckTarget_ = 0.0f;
            juce::Thread::sleep ((int) kDuckMs);
            ampA_.commitStaged();
            ampB_.commitStaged();
            if (job->setCab)
            {
                if (job->cab == juce::File()) cab_.unload();
                else if (! (okCab = cab_.load (job->cab)))
                    error = job->cab.getFileName() + ": not a readable IR";
            }
            if (job->setSpace)
            {
                if (job->space == juce::File()) reverb_.unloadSpace();
                else if (! (okSpace = reverb_.loadSpace (job->space)))
                    error = job->space.getFileName() + ": not a readable IR";
            }

            juce::MessageManager::callAsync ([weak = weakThis_, p = std::move (*job), okA, okB, okCab, okSpace, error, gen]
            {
                if (auto* self = weak.get())
                    self->finishPatch (p, okA, okB, okCab, okSpace, error, gen);
            });
        }
    }
}

void NAMRandomProcessor::applyParams (const RigPatch& p)
{
    applyingPatch_ = true;
    for (const auto& [id, value] : p.params)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (value);
            prm->endChangeGesture();
        }
    }
    applyingPatch_ = false;
    paramsDirty_ = false;
}

void NAMRandomProcessor::finishPatch (const RigPatch& p, bool okA, bool okB, bool okCab, bool okSpace,
                                      juce::String error, int generation)
{
    applyParams (p);
    if (p.setAmps)
    {
        if (okA) currentAmpAPath = p.ampA.getFullPathName();
        if (okB) currentAmpBPath = p.ampB.getFullPathName();
    }
    if (p.setCab && okCab) currentCabPath = p.cab.getFullPathName();
    if (p.setSpace && okSpace) currentSpacePath = p.space.getFullPathName();
    lastLoadError = error;

    updateLatency();
    if (p.pushHistory) history_.push (captureSnapshot());
    ++rigVersion_;

    if (p.setAmps) modelFault_ = false;
    levelRelearn_ = true;
    if (generation == generation_.load())
    {
        duckTarget_ = 1.0f;
        busy_ = false;
    }
}

void NAMRandomProcessor::updateLatency()
{
    const int lat = juce::jmax (ampA_.getLatencySamples(), ampB_.isLoaded() ? ampB_.getLatencySamples() : 0);
    if (lat != getLatencySamples()) setLatencySamples (lat);
}

//==============================================================================
//  Snapshots, undo, state
//==============================================================================
void NAMRandomProcessor::parameterChanged (const juce::String&, float)
{
    if (! applyingPatch_) paramsDirty_ = true;
}

void NAMRandomProcessor::timerCallback()
{
    if (midiRoll_.exchange (false)) randomize();

    // Push one undo snapshot ~1.5 s after the user (or automation) stops
    // moving sound parameters.
    if (paramsDirty_.exchange (false))  quietTicks_ = 15;
    else if (quietTicks_ > 0 && --quietTicks_ == 0) history_.push (captureSnapshot());
}

juce::ValueTree NAMRandomProcessor::captureSnapshot() const
{
    juce::ValueTree params (apvts.state.getType());
    for (const auto& id : ParamIDs::soundIds())
    {
        juce::ValueTree prm ("PARAM");
        prm.setProperty ("id", id, nullptr);
        prm.setProperty ("value", apvts.getRawParameterValue (id)->load(), nullptr);
        params.appendChild (prm, nullptr);
    }
    juce::ValueTree paths ("Paths");
    paths.setProperty ("ampA", currentAmpAPath, nullptr);
    paths.setProperty ("ampB", currentAmpBPath, nullptr);
    paths.setProperty ("cab",  currentCabPath,  nullptr);
    paths.setProperty ("space", currentSpacePath, nullptr);

    juce::ValueTree root ("Snapshot");
    root.appendChild (params, nullptr);
    root.appendChild (paths, nullptr);
    return root;
}

void NAMRandomProcessor::restoreSnapshot (const juce::ValueTree& v, bool pushHistory)
{
    if (! v.isValid()) return;
    auto state = v.getChildWithName (apvts.state.getType());
    if (! state.isValid()) state = v;

    RigPatch p;
    p.pushHistory = pushHistory;
    const auto& sound = ParamIDs::soundIds();
    for (const auto& prm : state)
    {
        const auto id = prm.getProperty ("id").toString();
        if (! sound.contains (id)) continue;      // ignore randomizer controls and retired params
        if (auto* ap = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
            p.set (id, ap->convertTo0to1 ((float) prm.getProperty ("value")));
    }

    const auto paths = v.getChildWithName ("Paths");
    if (paths.isValid())
    {
        auto file = [&] (const char* key) { const auto s = paths.getProperty (key).toString(); return s.isNotEmpty() ? juce::File (s) : juce::File(); };
        p.setAmps = true;
        p.ampA = file ("ampA");
        p.ampB = file ("ampB");
        p.setCab = true;
        p.cab = file ("cab");
        p.setSpace = true;
        p.space = file ("space");
    }
    requestPatch (std::move (p));
}

void NAMRandomProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("Snapshot");
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (captureSnapshot().getChildWithName ("Paths").createCopy(), nullptr);
    for (int l = 0; l < kNumLibraries; ++l)
        root.setProperty (libraryKey (l), libDir_[(size_t) l].getFullPathName(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void NAMRandomProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto v = juce::ValueTree::fromXml (*xml);
    if (! v.isValid()) return;

    for (int l = 0; l < kNumLibraries; ++l)
        if (const auto d = v.getProperty (libraryKey (l)).toString(); d.isNotEmpty())
            libDir_[(size_t) l] = juce::File (d);
    requestRescan();

    const auto state = v.getChildWithName (apvts.state.getType());
    if (state.isValid()) apvts.replaceState (state.createCopy());

    // Load synchronously: a host may render right after restoring a session.
    {
        const juce::ScopedLock sl (reqLock_);
        pending_.reset();
        ++generation_;
    }
    const auto paths = v.getChildWithName ("Paths");
    auto restore = [&] (AmpModel& amp, const char* key, juce::String& current)
    {
        const auto path = paths.getProperty (key).toString();
        if (path.isNotEmpty() && amp.load (juce::File (path))) current = path;
        else { amp.unload(); current.clear(); }
    };
    restore (ampA_, "ampA", currentAmpAPath);
    restore (ampB_, "ampB", currentAmpBPath);
    const auto cabPath = paths.getProperty ("cab").toString();
    if (cabPath.isNotEmpty() && cab_.load (juce::File (cabPath))) currentCabPath = cabPath;
    else { cab_.unload(); currentCabPath.clear(); }
    const auto spacePath = paths.getProperty ("space").toString();
    if (spacePath.isNotEmpty() && reverb_.loadSpace (juce::File (spacePath))) currentSpacePath = spacePath;
    else { reverb_.unloadSpace(); currentSpacePath.clear(); }

    updateLatency();
    history_.clear();
    history_.push (captureSnapshot());
    ++rigVersion_;
    duckTarget_ = 1.0f;
    busy_ = false;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NAMRandomProcessor();
}
