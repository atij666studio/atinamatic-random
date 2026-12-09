// =============================================================================
//  Randomizer.h — rolls a GenreProfile + lock mask into a RigPatch, biased by
//  CHAOS and the active dice mode. It never touches the parameters itself:
//  the processor applies the patch together with the newly loaded models so
//  the new tone lands in one go.
// =============================================================================
#pragma once
#include "GenreProfile.h"
#include "ModelBank.h"
#include "ParamIDs.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <random>

enum class DiceMode { Balanced = 0, Aggressive = 1, Experimental = 2 };

/** A set of parameter values (normalised 0..1) plus optional model / IR
    changes. Empty files with setAmps / setCab mean "unload". */
struct RigPatch
{
    std::vector<std::pair<juce::String, float>> params;
    bool setAmps { false };
    juce::File ampA, ampB;
    bool setCab { false };
    juce::File cab;
    bool setSpace { false };   // reverb Space IR
    juce::File space;
    bool pushHistory { true };

    void set (const juce::String& id, float v) { params.emplace_back (id, juce::jlimit (0.0f, 1.0f, v)); }
};

struct RollSettings
{
    const GenreProfile* genre = nullptr;
    float chaos = 0.35f;
    DiceMode dice = DiceMode::Balanced;
    bool lockGain = false, lockEQ = false, lockCab = false, lockGate = false;
    bool rollCab = true;     // Amp + Cab mode (Full Rig captures bring their own cab)
    bool rollFx = true;      // All FX on and FX not locked
    bool onlineSpaces = false;   // Online Random will fetch a Space IR if none is local
};

class Randomizer
{
public:
    Randomizer() : rng_ (std::random_device{}()) {}

    RigPatch roll (const juce::AudioProcessorValueTreeState& apvts, const ModelBank& ampBank,
                   const ModelBank& cabBank, const ModelBank& spaceBank, const RollSettings& s)
    {
        const auto& g = *s.genre;
        const float c = effectiveChaos (s);
        RigPatch p;

        if (! s.lockGain)
        {
            p.set (ParamIDs::gain,      draw (g.gain, c));
            p.set (ParamIDs::tightness, draw (g.tightness, c));
            // Models with knobs: knob 1 is usually the amp's own gain.
            p.set (ParamIDs::modelKnob[0], draw (g.gain, c));
            for (size_t k = 1; k < ParamIDs::modelKnob.size(); ++k)
                p.set (ParamIDs::modelKnob[k], draw ({ 0.0f, 1.0f, 0.25f, 0.75f }, c));
        }
        if (! s.lockEQ)
        {
            p.set (ParamIDs::presence, draw (g.presence, c));
            p.set (ParamIDs::body,     draw (g.body,     c));
            p.set (ParamIDs::mids,     draw (g.mids,     c));
        }
        if (! s.lockGate) p.set (ParamIDs::gateThr,   draw (g.gateThr, c));
        if (s.rollCab && ! s.lockCab) p.set (ParamIDs::cabBright, draw (g.cabBrightness, c));

        // Parameter linking — "good taste bias".
        if (! s.lockEQ)
        {
            auto& pres = valueRef (p, ParamIDs::presence);
            if (valueOf (p, apvts, ParamIDs::gain) > 0.7f)      pres = juce::jmin (pres, 0.65f); // high gain → tame ice-pick
            if (valueOf (p, apvts, ParamIDs::cabBright) < 0.3f) pres = juce::jmax (pres, 0.35f); // dark cab → open up
        }

        // ----- Amp model picks -----
        const auto amps = ampBank.entries();
        if (! s.lockGain && ! amps->empty())
        {
            p.setAmps = true;
            float wLo, wHi;
            const auto idxs = ampCandidates (*amps, ampBank, g, c, wLo, wHi);
            std::uniform_int_distribution<size_t> di (0, idxs.size() - 1);
            p.ampA = (*amps)[(size_t) idxs[di (rng_)]].file;

            // An amp with its own gain knob: dial that knob into the genre's window.
            const auto ga = ampBank.gainOf (p.ampA);
            if (ga.valid() && std::abs (ga.hi - ga.lo) > 0.15f)
            {
                const float lo = juce::jlimit (ga.minScore(), ga.maxScore(), wLo);
                const float hi = juce::jlimit (ga.minScore(), ga.maxScore(), wHi);
                const float target = std::uniform_real_distribution<float> (lo, juce::jmax (lo, hi)) (rng_);
                valueRef (p, ParamIDs::modelKnob[0]) = juce::jlimit (0.0f, 1.0f, (target - ga.lo) / (ga.hi - ga.lo));
            }

            float ampMix = 0.0f;
            const bool blend = g.allowMultiAmp && c > 0.55f && uniform() < (c - 0.4f);
            if (blend && idxs.size() > 1)
            {
                auto b = di (rng_);
                for (int safety = 4; (*amps)[(size_t) idxs[b]].file == p.ampA && --safety > 0;) b = di (rng_);
                p.ampB = (*amps)[(size_t) idxs[b]].file;
                ampMix = std::uniform_real_distribution<float> (0.20f, 0.55f) (rng_);
            }
            p.set (ParamIDs::ampMix, ampMix);
        }

        // ----- Cab pick -----
        const auto cabs = cabBank.entries();
        if (s.rollCab && ! s.lockCab && ! cabs->empty())
        {
            p.setCab = true;
            const auto idxs = ModelBank::filtered (*cabs, g.cabKeywords, {});
            std::uniform_int_distribution<size_t> di (0, idxs.size() - 1);
            p.cab = (*cabs)[(size_t) idxs[di (rng_)]].file;
        }

        if (s.rollFx)
        {
            for (int b = 0; b < FxBlocks::Count; ++b)
                rollFx (p, g, b, c, false);
            chooseSpace (p, spaceBank, s.onlineSpaces);
        }
        return p;
    }

    /** True when the patch switches the reverb on as a Space IR. */
    static bool wantsSpace (const RigPatch& p)
    {
        float on = 0.0f, type = 0.0f;
        for (const auto& [id, v] : p.params)
        {
            if (id == ParamIDs::revOn)   on = v;
            if (id == ParamIDs::revType) type = v;
        }
        return on > 0.5f && type > 0.5f;
    }

    /** Re-rolls one pedal only, keeping it switched on. */
    RigPatch rollOneFx (const RollSettings& s, int block, const ModelBank& spaceBank)
    {
        RigPatch p;
        rollFx (p, *s.genre, block, effectiveChaos (s), true);
        if (block == FxBlocks::Reverb) chooseSpace (p, spaceBank, s.onlineSpaces);
        return p;
    }

private:
    std::mt19937 rng_;

    static float effectiveChaos (const RollSettings& s)
    {
        switch (s.dice)
        {
            case DiceMode::Balanced:     return s.chaos * 0.85f;
            case DiceMode::Aggressive:   return juce::jmin (1.0f, s.chaos * 1.15f + 0.10f);
            case DiceMode::Experimental: return juce::jmin (1.0f, s.chaos * 1.35f + 0.20f);
        }
        return s.chaos;
    }

    /** Amps whose measured gain fits the genre's window (widened by chaos).
        Falls back to the amps nearest the window, and to filename keywords
        while nothing has been analysed yet. */
    static std::vector<int> ampCandidates (const ModelBank::Entries& amps, const ModelBank& bank,
                                           const GenreProfile& g, float chaos01, float& wLo, float& wHi)
    {
        const float widen = 0.25f * chaos01;
        wLo = juce::jmax (0.0f, g.ampGainMin - widen);
        wHi = juce::jmin (1.0f, g.ampGainMax + widen);

        std::vector<int> inside;
        std::vector<std::pair<float, int>> byDistance;
        for (int i = 0; i < (int) amps.size(); ++i)
        {
            const auto r = bank.gainOf (amps[(size_t) i].file);
            if (! r.valid()) continue;
            const float d = juce::jmax (0.0f, wLo - r.maxScore(), r.minScore() - wHi);
            if (d <= 0.0f) inside.push_back (i);
            byDistance.emplace_back (d, i);
        }
        if (! inside.empty()) return inside;
        if (byDistance.empty()) return ModelBank::filtered (amps, g.ampKeywords, g.ampAvoid);

        std::sort (byDistance.begin(), byDistance.end());
        std::vector<int> nearest;
        for (size_t k = 0; k < byDistance.size() && k < 3; ++k) nearest.push_back (byDistance[k].second);
        return nearest;
    }

    float uniform() { return std::uniform_real_distribution<float> (0.0f, 1.0f) (rng_); }

    float draw (const ParamRange& r, float chaos01)
    {
        float lo, hi; r.expand (chaos01, lo, hi);
        std::uniform_real_distribution<float> u (lo, hi);
        float v = u (rng_);
        if (chaos01 < 0.5f) v = 0.5f * (v + u (rng_));   // bias toward centre at low chaos
        return juce::jlimit (0.0f, 1.0f, v);
    }

    void rollFx (RigPatch& p, const GenreProfile& g, int block, float chaos01, bool forceOn)
    {
        const auto& desc = FxBlocks::all()[(size_t) block];
        const auto& fp   = g.fx[(size_t) block];

        // Chaos pulls every pedal's odds toward a coin flip.
        const float chance = juce::jmap (chaos01 * 0.5f, fp.onChance, 0.5f);
        const bool on = forceOn || uniform() < chance;
        p.set (desc.onId, on ? 1.0f : 0.0f);
        if (! on) return;

        if (const int nTypes = desc.numTypes(); nTypes > 0)
        {
            std::vector<float> w (fp.typeWeights.begin(), fp.typeWeights.begin() + nTypes);
            for (auto& x : w) x = x + chaos01 * 0.25f;                  // chaos lets rarer types through
            const int type = std::discrete_distribution<int> (w.begin(), w.end()) (rng_);
            p.set (desc.typeId, nTypes > 1 ? (float) type / (float) (nTypes - 1) : 0.0f);
        }
        for (int k = 0; k < desc.numKnobs(); ++k)
            p.set (desc.knobIds[(size_t) k], draw (fp.knobs[(size_t) k], chaos01));
    }

    /** A Space IR reverb gets a random IR from the Space folder; with none
        available (and no Online Random to fetch one) it falls back to Classic. */
    void chooseSpace (RigPatch& p, const ModelBank& spaceBank, bool online)
    {
        if (! wantsSpace (p)) return;
        const auto spaces = spaceBank.entries();
        if (! spaces->empty())
        {
            p.setSpace = true;
            p.space = (*spaces)[std::uniform_int_distribution<size_t> (0, spaces->size() - 1) (rng_)].file;
        }
        else if (! online)
            valueRef (p, ParamIDs::revType) = 0.0f;
    }

    static float& valueRef (RigPatch& p, const char* id)
    {
        for (auto& kv : p.params) if (kv.first == id) return kv.second;
        p.params.emplace_back (id, 0.5f);
        return p.params.back().second;
    }
    static float valueOf (const RigPatch& p, const juce::AudioProcessorValueTreeState& apvts, const char* id)
    {
        for (auto& kv : p.params) if (kv.first == id) return kv.second;
        if (auto* prm = apvts.getParameter (id)) return prm->getValue();
        return 0.0f;
    }
};
