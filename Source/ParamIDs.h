// =============================================================================
//  ParamIDs.h — parameter IDs, normalised-value → unit mappings and the FX
//  block table. Shared by the processor (DSP), randomizer and editor so each
//  mapping exists exactly once.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

namespace ParamIDs
{
    // ----- Randomizer controls (not part of a sound snapshot) -----
    inline constexpr const char* chaos      = "chaos";
    inline constexpr const char* genre      = "genre";
    inline constexpr const char* dice       = "dice";
    inline constexpr const char* fullRig    = "fullRigMode"; // true = captures already include the cab: IR loader off
    inline constexpr const char* allFx      = "allFx";     // master switch for every FX pedal
    inline constexpr const char* online     = "onlineRandom"; // Randomize pulls captures / IRs from TONE3000
    inline constexpr const char* lockGain   = "lockGain";
    inline constexpr const char* lockEQ     = "lockEQ";
    inline constexpr const char* lockCab    = "lockCab";
    inline constexpr const char* lockGate   = "lockGate";
    inline constexpr const char* lockFx     = "lockFx";
    inline constexpr const char* autoLevel  = "autoLevel"; // match every rig's loudness

    // ----- Amp + cab -----
    inline constexpr const char* gain       = "gain";
    inline constexpr const char* tightness  = "tightness";
    inline constexpr const char* presence   = "presence";
    inline constexpr const char* body       = "body";
    inline constexpr const char* mids       = "mids";
    inline constexpr const char* gateThr    = "gateThr";
    inline constexpr const char* cabBright  = "cabBright";
    inline constexpr const char* mix        = "mix";
    inline constexpr const char* output     = "output";
    inline constexpr const char* ampMix     = "ampMix";   // 0 = A only, 1 = B only

    // Knobs of a conditioned amp model (shared by amp A and B).
    inline constexpr int kNumModelKnobs = 4;
    inline constexpr std::array<const char*, kNumModelKnobs> modelKnob { "modelP1", "modelP2", "modelP3", "modelP4" };

    // ----- FX -----
    inline constexpr const char* drvOn = "drvOn", *drvType = "drvType", *drvDrive = "drvDrive", *drvTone = "drvTone", *drvLevel = "drvLevel";
    inline constexpr const char* modOn = "modOn", *modType = "modType", *modRate  = "modRate",  *modDepth = "modDepth", *modMix = "modMix";
    inline constexpr const char* dlyOn = "dlyOn", *dlyType = "dlyType", *dlyTime  = "dlyTime",  *dlyFeedback = "dlyFeedback", *dlyMix = "dlyMix";
    inline constexpr const char* revOn = "revOn", *revType = "revType", *revSize = "revSize", *revTone  = "revTone",  *revMix = "revMix";
    inline constexpr const char* eqOn  = "eqOn",  *eqLow   = "eqLow",   *eqMidFreq = "eqMidFreq", *eqMidGain = "eqMidGain", *eqHigh = "eqHigh";
}

// Normalised 0..1 parameter value → physical unit.
namespace Maps
{
    inline float expMap (float t, float lo, float hi) { return lo * std::pow (hi / lo, juce::jlimit (0.0f, 1.0f, t)); }

    inline float gainDb     (float v) { return juce::jmap (v, -6.0f, 18.0f); }
    inline float tightHz    (float v) { return juce::jmap (v, 60.0f, 220.0f); }
    inline float toneDb     (float v) { return juce::jmap (v, -6.0f, 6.0f); }    // body / mids / presence / cab bright
    inline float gateDb     (float v) { return juce::jmap (v, -100.0f, -40.0f); }   // DI level; 0 = off
    inline float outputDb   (float v) { return juce::jmap (v, -24.0f, 12.0f); }

    inline float modRateHz  (float v) { return expMap (v, 0.05f, 8.0f); }
    inline float dlyTimeMs  (float v) { return expMap (v, 60.0f, 1200.0f); }
    inline float dlyFeedback(float v) { return v * 0.9f; }
    inline float eqLowHz    (float v) { return expMap (v, 20.0f, 400.0f); }
    inline float eqMidHz    (float v) { return expMap (v, 250.0f, 4000.0f); }
    inline float eqMidDb    (float v) { return juce::jmap (v, -9.0f, 9.0f); }
    inline float eqHighHz   (float v) { return expMap (v, 2000.0f, 20000.0f); }
}

// One FX pedal: its on/off + optional type choice + up to four knobs.
struct FxBlockDesc
{
    const char* name;
    const char* onId;
    const char* typeId;                        // nullptr when the block has no type
    std::array<const char*, 4> typeNames;      // nullptr-terminated
    std::array<const char*, 4> knobIds;        // nullptr-terminated
    std::array<const char*, 4> knobNames;

    int numTypes() const { int n = 0; while (n < 4 && typeNames[(size_t) n] != nullptr) ++n; return n; }
    int numKnobs() const { int n = 0; while (n < 4 && knobIds[(size_t) n]   != nullptr) ++n; return n; }
    juce::StringArray types() const { juce::StringArray a; for (int i = 0; i < numTypes(); ++i) a.add (typeNames[(size_t) i]); return a; }
};

namespace FxBlocks
{
    enum Index { Drive = 0, Mod, Delay, Reverb, EQ, Count };

    inline const std::array<FxBlockDesc, Count>& all()
    {
        using namespace ParamIDs;
        static const std::array<FxBlockDesc, Count> blocks {{
            { "DRIVE",  drvOn, drvType, { "Boost", "Overdrive", "Distortion", "Fuzz" },
                                        { drvDrive, drvTone, drvLevel, nullptr },        { "Drive", "Tone", "Level", nullptr } },
            { "MOD",    modOn, modType, { "Chorus", "Flanger", "Phaser", "Tremolo" },
                                        { modRate, modDepth, modMix, nullptr },          { "Rate", "Depth", "Mix", nullptr } },
            { "DELAY",  dlyOn, dlyType, { "Digital", "Tape", "Ping-Pong", nullptr },
                                        { dlyTime, dlyFeedback, dlyMix, nullptr },       { "Time", "Feedback", "Mix", nullptr } },
            { "REVERB", revOn, revType, { "Classic", "Space IR", nullptr, nullptr },
                                        { revSize, revTone, revMix, nullptr },           { "Size", "Tone", "Mix", nullptr } },
            { "EQ",     eqOn,  nullptr, { nullptr, nullptr, nullptr, nullptr },
                                        { eqLow, eqMidFreq, eqMidGain, eqHigh },         { "Low Cut", "Mid Freq", "Mid Gain", "High Cut" } },
        }};
        return blocks;
    }
}

namespace ParamIDs
{
    /** Every parameter that shapes the sound — what undo, favourites and
        snapshots store and recall. Randomizer controls (chaos, genre, dice,
        rig mode, locks) are deliberately excluded so recalling a sound never
        flips the user's own settings. */
    inline const juce::StringArray& soundIds()
    {
        static const juce::StringArray ids = []
        {
            juce::StringArray a { gain, tightness, presence, body, mids, gateThr, cabBright, mix, output, ampMix };
            for (auto* id : modelKnob) a.add (id);
            for (const auto& b : FxBlocks::all())
            {
                a.add (b.onId);
                if (b.typeId != nullptr) a.add (b.typeId);
                for (int k = 0; k < b.numKnobs(); ++k) a.add (b.knobIds[(size_t) k]);
            }
            return a;
        }();
        return ids;
    }
}
