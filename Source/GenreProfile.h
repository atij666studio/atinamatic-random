// =============================================================================
//  GenreProfile.h — musically-constrained parameter ranges per genre
//
//  Each profile defines preferred and hard-min/max ranges for the macro
//  controls. The Randomizer biases its draws toward the preferred zone and
//  hard-clamps to the safe range. Bumping CHAOS widens the draw window
//  toward the hard limits. FX profiles add how likely each pedal is to be
//  switched on, which of its types the genre favours and its knob ranges.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include "ParamIDs.h"
#include <array>
#include <vector>

struct ParamRange
{
    float hardMin{ 0.0f }, hardMax{ 1.0f };
    float prefMin{ 0.2f }, prefMax{ 0.6f };

    // Expand pref window outward toward [hardMin..hardMax] as chaos rises.
    void expand (float chaos01, float& outMin, float& outMax) const noexcept
    {
        chaos01 = juce::jlimit (0.0f, 1.0f, chaos01);
        outMin  = juce::jmap (chaos01, prefMin, hardMin);
        outMax  = juce::jmap (chaos01, prefMax, hardMax);
        if (outMin > outMax) std::swap (outMin, outMax);
    }
};

struct FxProfile
{
    float onChance { 0.0f };                   // probability the pedal is switched on
    std::array<float, 4> typeWeights { 1, 1, 1, 1 };
    std::array<ParamRange, 4> knobs {};        // same order as FxBlockDesc::knobIds
};

struct GenreProfile
{
    juce::String name;

    // Macro ranges — values are normalised 0..1 in the parameter space.
    ParamRange gain;        // amp drive amount (input level into the amp)
    ParamRange tightness;   // pre-amp HPF amount (low-cut tightness)
    ParamRange presence;    // post-amp high-shelf
    ParamRange body;        // post-amp low-shelf
    ParamRange mids;        // post-amp mid peak
    ParamRange gateThr;     // gate threshold (0..1 maps -100..-40 dBFS)
    ParamRange cabBrightness; // 0 = darkest, 1 = brightest

    // Measured amp gain the genre wants (AmpAnalyser score: 0 clean .. 1 high
    // gain). This decides which amps are eligible; chaos widens it.
    float ampGainMin { 0.0f }, ampGainMax { 1.0f };

    // Keyword hints, used only for models that have not been analysed yet.
    juce::StringArray ampKeywords;     // prefer models matching any of these
    juce::StringArray ampAvoid;        // avoid models matching these
    juce::StringArray cabKeywords;     // prefer cabs matching these

    // Multi-amp blending — at high chaos, allow blending two different amps.
    bool allowMultiAmp { true };

    std::array<FxProfile, FxBlocks::Count> fx;
};

namespace GenreProfiles
{
    // Shared FX starting points; genres override what they care about.
    inline std::array<FxProfile, FxBlocks::Count> defaultFx()
    {
        std::array<FxProfile, FxBlocks::Count> fx;
        //                      chance  type weights               knob ranges { hardMin, hardMax, prefMin, prefMax }
        fx[FxBlocks::Drive]  = { 0.40f, { 0.3f, 0.5f, 0.2f, 0.0f }, {{ { 0.0f, 0.8f, 0.10f, 0.45f }, { 0.2f, 0.9f, 0.40f, 0.70f }, { 0.4f, 1.0f, 0.55f, 0.80f }, {} }} };
        fx[FxBlocks::Mod]    = { 0.20f, { 0.5f, 0.2f, 0.2f, 0.1f }, {{ { 0.0f, 0.8f, 0.15f, 0.45f }, { 0.1f, 1.0f, 0.30f, 0.65f }, { 0.1f, 1.0f, 0.35f, 0.70f }, {} }} };
        fx[FxBlocks::Delay]  = { 0.40f, { 0.5f, 0.4f, 0.1f, 0.0f }, {{ { 0.1f, 0.9f, 0.30f, 0.60f }, { 0.0f, 0.7f, 0.15f, 0.40f }, { 0.05f, 0.5f, 0.10f, 0.28f }, {} }} };
        fx[FxBlocks::Reverb] = { 0.55f, { 1.0f, 0.6f, 0.0f, 0.0f }, {{ { 0.0f, 0.9f, 0.20f, 0.55f }, { 0.2f, 0.9f, 0.35f, 0.65f }, { 0.05f, 0.5f, 0.10f, 0.28f }, {} }} };
        fx[FxBlocks::EQ]     = { 0.35f, { 1.0f, 0.0f, 0.0f, 0.0f }, {{ { 0.0f, 0.6f, 0.15f, 0.40f }, { 0.1f, 0.9f, 0.30f, 0.65f }, { 0.25f, 0.8f, 0.40f, 0.62f }, { 0.4f, 1.0f, 0.60f, 0.90f } }} };
        return fx;
    }

    inline GenreProfile metal()
    {
        GenreProfile g; g.name = "Metal";
        g.ampGainMin = 0.78f; g.ampGainMax = 1.00f;
        g.gain          = { 0.40f, 1.00f, 0.65f, 0.95f };
        g.tightness     = { 0.20f, 0.95f, 0.50f, 0.85f };
        g.presence      = { 0.30f, 0.85f, 0.45f, 0.70f };
        g.body          = { 0.10f, 0.70f, 0.30f, 0.55f };
        g.mids          = { 0.10f, 0.80f, 0.25f, 0.55f };
        g.gateThr       = { 0.30f, 0.75f, 0.45f, 0.65f };
        g.cabBrightness = { 0.20f, 0.90f, 0.45f, 0.80f };
        g.ampKeywords   = { "5150","6505","mesa","rect","engl","peavey","diezel","jcm","mark","savage","krank" };
        g.ampAvoid      = { "fender","clean","twin","champ","princeton" };
        g.cabKeywords   = { "v30","mesa","4x12","cb","oversize" };
        g.fx = defaultFx();
        // Classic tight-boost-into-high-gain: low drive, high level.
        g.fx[FxBlocks::Drive]  = { 0.75f, { 0.35f, 0.65f, 0.0f, 0.0f }, {{ { 0.0f, 0.5f, 0.00f, 0.25f }, { 0.3f, 0.9f, 0.50f, 0.75f }, { 0.5f, 1.0f, 0.70f, 0.90f }, {} }} };
        g.fx[FxBlocks::Mod].onChance    = 0.08f;
        g.fx[FxBlocks::Mod].typeWeights = { 0.3f, 0.4f, 0.3f, 0.0f };
        g.fx[FxBlocks::Delay].onChance  = 0.30f;
        g.fx[FxBlocks::Reverb].onChance = 0.45f;
        g.fx[FxBlocks::Reverb].knobs[0] = { 0.0f, 0.7f, 0.10f, 0.40f };
        g.fx[FxBlocks::Reverb].knobs[2] = { 0.05f, 0.35f, 0.08f, 0.18f };
        g.fx[FxBlocks::EQ].onChance     = 0.50f;
        return g;
    }
    inline GenreProfile djent()
    {
        auto g = metal(); g.name = "Djent";
        g.ampGainMin = 0.80f; g.ampGainMax = 1.00f;
        g.gain          = { 0.50f, 0.95f, 0.65f, 0.85f };
        g.tightness     = { 0.45f, 0.95f, 0.65f, 0.90f };
        g.presence      = { 0.35f, 0.90f, 0.55f, 0.80f };
        g.body          = { 0.05f, 0.55f, 0.20f, 0.40f };
        g.mids          = { 0.10f, 0.55f, 0.20f, 0.40f }; // scooped
        g.ampKeywords   = { "5150","6505","fortin","nameless","mesa","rect","mark iv","mark v","axe","kemper" };
        g.fx[FxBlocks::Drive].onChance  = 0.85f;
        g.fx[FxBlocks::Delay].onChance  = 0.25f;
        g.fx[FxBlocks::Reverb].onChance = 0.35f;
        return g;
    }
    inline GenreProfile prog()
    {
        auto g = metal(); g.name = "Prog";
        g.ampGainMin = 0.62f; g.ampGainMax = 0.92f;
        g.gain          = { 0.30f, 0.90f, 0.50f, 0.78f };
        g.tightness     = { 0.30f, 0.80f, 0.45f, 0.70f };
        g.mids          = { 0.30f, 0.80f, 0.45f, 0.70f };
        g.ampKeywords   = { "mark","mesa","engl","cornford","diezel","bogner","friedman","matchless" };
        g.fx[FxBlocks::Mod].onChance    = 0.25f;
        g.fx[FxBlocks::Delay].onChance  = 0.55f;
        g.fx[FxBlocks::Reverb].onChance = 0.55f;
        return g;
    }
    inline GenreProfile rock()
    {
        GenreProfile g; g.name = "Rock";
        g.ampGainMin = 0.40f; g.ampGainMax = 0.82f;
        g.gain          = { 0.20f, 0.80f, 0.40f, 0.65f };
        g.tightness     = { 0.10f, 0.70f, 0.25f, 0.55f };
        g.presence      = { 0.20f, 0.75f, 0.40f, 0.65f };
        g.body          = { 0.20f, 0.75f, 0.40f, 0.65f };
        g.mids          = { 0.30f, 0.80f, 0.45f, 0.70f };
        g.gateThr       = { 0.10f, 0.55f, 0.25f, 0.45f };
        g.cabBrightness = { 0.25f, 0.80f, 0.40f, 0.65f };
        g.ampKeywords   = { "marshall","plexi","jcm800","ac30","vox","fender","hiwatt","orange","friedman","bogner" };
        g.cabKeywords   = { "g12","greenback","creamback","2x12","4x12","v30" };
        g.fx = defaultFx();
        g.fx[FxBlocks::Drive].onChance    = 0.60f;
        g.fx[FxBlocks::Drive].typeWeights = { 0.2f, 0.45f, 0.25f, 0.10f };
        g.fx[FxBlocks::Mod].typeWeights   = { 0.3f, 0.3f, 0.35f, 0.05f };
        g.fx[FxBlocks::Delay].typeWeights = { 0.3f, 0.6f, 0.1f, 0.0f };
        return g;
    }
    inline GenreProfile clean()
    {
        GenreProfile g; g.name = "Clean";
        g.ampGainMin = 0.00f; g.ampGainMax = 0.30f;
        g.gain          = { 0.00f, 0.45f, 0.10f, 0.30f };
        g.tightness     = { 0.00f, 0.40f, 0.05f, 0.25f };
        g.presence      = { 0.20f, 0.70f, 0.35f, 0.55f };
        g.body          = { 0.30f, 0.80f, 0.45f, 0.70f };
        g.mids          = { 0.20f, 0.65f, 0.35f, 0.55f };
        g.gateThr       = { 0.00f, 0.40f, 0.05f, 0.25f };
        g.cabBrightness = { 0.30f, 0.80f, 0.45f, 0.70f };
        g.ampKeywords   = { "fender","twin","deluxe","princeton","ac30","matchless","roland","jc-120","clean" };
        g.ampAvoid      = { "5150","6505","rect","metal","fortin","krank","diezel" };
        g.cabKeywords   = { "twin","2x12","1x12","jensen","g12","blue","silver" };
        g.allowMultiAmp = false;
        g.fx = defaultFx();
        g.fx[FxBlocks::Drive].onChance    = 0.20f;
        g.fx[FxBlocks::Drive].typeWeights = { 0.5f, 0.5f, 0.0f, 0.0f };
        g.fx[FxBlocks::Mod].onChance      = 0.50f;
        g.fx[FxBlocks::Mod].typeWeights   = { 0.55f, 0.05f, 0.15f, 0.25f };
        g.fx[FxBlocks::Delay].onChance    = 0.50f;
        g.fx[FxBlocks::Reverb].onChance   = 0.75f;
        return g;
    }
    inline GenreProfile ambient()
    {
        auto g = clean(); g.name = "Ambient";
        g.ampGainMin = 0.00f; g.ampGainMax = 0.35f;
        g.gain          = { 0.00f, 0.50f, 0.10f, 0.30f };
        g.body          = { 0.30f, 0.85f, 0.50f, 0.75f };
        g.cabBrightness = { 0.10f, 0.60f, 0.25f, 0.50f };
        g.fx[FxBlocks::Drive].onChance  = 0.15f;
        g.fx[FxBlocks::Mod].onChance    = 0.70f;
        g.fx[FxBlocks::Mod].typeWeights = { 0.5f, 0.1f, 0.2f, 0.2f };
        g.fx[FxBlocks::Delay]  = { 0.95f, { 0.3f, 0.4f, 0.3f, 0.0f }, {{ { 0.3f, 1.0f, 0.55f, 0.90f }, { 0.3f, 0.95f, 0.45f, 0.75f }, { 0.2f, 0.8f, 0.30f, 0.55f }, {} }} };
        g.fx[FxBlocks::Reverb] = { 0.98f, { 0.35f, 1.0f, 0.0f, 0.0f }, {{ { 0.5f, 1.0f, 0.75f, 1.00f }, { 0.2f, 0.9f, 0.40f, 0.70f }, { 0.3f, 1.0f, 0.45f, 0.75f }, {} }} };
        return g;
    }
    inline GenreProfile experimental()
    {
        GenreProfile g; g.name = "Experimental";
        g.ampGainMin = 0.00f; g.ampGainMax = 1.00f;
        g.gain          = { 0.00f, 1.00f, 0.20f, 0.90f };
        g.tightness     = { 0.00f, 1.00f, 0.10f, 0.90f };
        g.presence      = { 0.00f, 1.00f, 0.10f, 0.90f };
        g.body          = { 0.00f, 1.00f, 0.10f, 0.90f };
        g.mids          = { 0.00f, 1.00f, 0.10f, 0.90f };
        g.gateThr       = { 0.00f, 0.85f, 0.10f, 0.70f };
        g.cabBrightness = { 0.00f, 1.00f, 0.10f, 0.90f };
        g.fx = defaultFx();
        for (auto& f : g.fx)
        {
            f.onChance = 0.5f;
            if (f.typeWeights[1] > 0.0f || f.typeWeights[2] > 0.0f) f.typeWeights = { 1, 1, 1, 1 };
            for (auto& k : f.knobs) k = { 0.0f, 1.0f, 0.10f, 0.90f };
        }
        g.fx[FxBlocks::Delay].knobs[1]  = { 0.0f, 0.95f, 0.10f, 0.85f };
        g.fx[FxBlocks::Delay].knobs[2]  = { 0.0f, 0.8f,  0.10f, 0.60f };
        g.fx[FxBlocks::Reverb].knobs[2] = { 0.0f, 0.8f,  0.10f, 0.60f };
        return g;
    }

    inline const std::vector<GenreProfile>& all()
    {
        static const std::vector<GenreProfile> v { metal(), djent(), prog(), rock(), clean(), ambient(), experimental() };
        return v;
    }
    inline juce::StringArray names()
    {
        juce::StringArray a;
        for (auto& g : all()) a.add (g.name);
        return a;
    }
    inline const GenreProfile& byIndex (int idx)
    {
        const auto& v = all();
        return v[(size_t) juce::jlimit (0, (int) v.size() - 1, idx)];
    }
}
