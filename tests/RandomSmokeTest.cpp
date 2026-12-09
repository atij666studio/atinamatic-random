// =============================================================================
//  RandomSmokeTest.cpp — offline end-to-end check of the real processor.
//
//    RandomSmokeTest <libraryRoot>     (expects <root>/amps and <root>/irs)
//
//  The test library (not in the repo; the captures belong to their makers):
//    amps/  5 .nam (wavenet.nam, lstm.nam and wavenet_a2_max.nam from
//           NeuralAmpModelerCore's example_models, one real capture, and a real
//           A2 capture in amps/a2/6505+ - GREEN - GAIN 5.nam), 3 GuitarML .json
//           (BluesJrAmp_VolKnob, fuzz_15, metal_face_model, from
//           GuitarML / BYOD), and a metadata.json (must be ignored)
//    irs/   2 cab IRs, one named DBL.wav
//
//  Scans the library, loads every amp model one by one, randomizes repeatedly
//  in Full Rig mode, exercises undo / redo, state save / restore, mono I/O and
//  oversized host blocks, and fails on any load error, NaN/Inf, silence or
//  runaway level. Prints a CPU figure per model. Build with
//  -DRANDOM_BUILD_TESTS=ON.
// =============================================================================
#include "../Source/AmpAnalyser.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/RandomSettingsStyle.h"
#include <cstdio>
#include <thread>

namespace
{
    int failures = 0;
    void check (bool ok, const juce::String& what)
    {
        std::printf ("  [%s] %s\n", ok ? " ok " : "FAIL", what.toRawUTF8());
        if (! ok) ++failures;
    }

    void pumpUntil (std::function<bool()> done, int timeoutMs = 20000)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (! done() && juce::Time::getMillisecondCounter() < end)
            juce::Thread::sleep (5);
        juce::Thread::sleep (20);   // let the message thread finish posting
    }

    struct Stats { float peak = 0.0f, rms = 0.0f; bool finite = true; double cpu = 0.0; };

    /** Plays `seconds` of plucked-string-ish test signal through the processor. */
    Stats play (NAMRandomProcessor& p, double sr, int block, int channels, double seconds)
    {
        juce::AudioBuffer<float> buf (channels, block);
        juce::MidiBuffer midi;
        juce::Random rng (1234);
        Stats s;
        double sumSq = 0.0; juce::int64 count = 0;
        const int blocks = (int) (seconds * sr / block);
        double phase = 0.0, env = 0.0;
        const auto t0 = juce::Time::getHighResolutionTicks();
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < block; ++i)
            {
                if ((b * block + i) % (int) (sr * 0.5) == 0) env = 0.3;   // new "pluck" every 0.5 s
                env *= 0.99995;
                phase += juce::MathConstants<double>::twoPi * 110.0 / sr;
                const float x = (float) (env * (std::sin (phase) + 0.3 * std::sin (3.0 * phase)) + 0.001 * (rng.nextFloat() - 0.5f));
                for (int c = 0; c < channels; ++c) buf.setSample (c, i, x);
            }
            p.processBlock (buf, midi);
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < block; ++i)
                {
                    const float y = buf.getSample (c, i);
                    if (! std::isfinite (y)) { s.finite = false; continue; }
                    s.peak = juce::jmax (s.peak, std::abs (y));
                    sumSq += (double) y * y; ++count;
                }
        }
        const double elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
        s.rms = (float) std::sqrt (sumSq / std::max<juce::int64> (1, count));
        s.cpu = 100.0 * elapsed / seconds;
        return s;
    }

    void setParam (NAMRandomProcessor& p, const char* id, float v)
    {
        p.apvts.getParameter (id)->setValueNotifyingHost (v);
    }

    juce::String describeFx (NAMRandomProcessor& p)
    {
        juce::String s;
        for (const auto& b : FxBlocks::all())
            if (p.apvts.getRawParameterValue (b.onId)->load() > 0.5f)
            {
                s << b.name;
                if (b.typeId != nullptr) s << "(" << b.typeNames[(size_t) p.apvts.getRawParameterValue (b.typeId)->load()] << ")";
                s << " ";
            }
        return s.isEmpty() ? juce::String ("-") : s;
    }

    void onMessageThread (std::function<void()> fn)
    {
        juce::MessageManager::getInstance()->callFunctionOnMessageThread ([] (void* f) -> void*
        {
            (*static_cast<std::function<void()>*> (f))();
            return nullptr;
        }, &fn);
    }

    /** First child (depth-first) that is a button or label whose text starts with `text`. */
    juce::Component* findByText (juce::Component& parent, const juce::String& text)
    {
        for (auto* c : parent.getChildren())
        {
            if (auto* b = dynamic_cast<juce::Button*> (c); b != nullptr && b->getButtonText().startsWith (text)) return c;
            if (auto* l = dynamic_cast<juce::Label*>  (c); l != nullptr && l->getText().startsWith (text))       return c;
            if (auto* r = findByText (*c, text)) return r;
        }
        return nullptr;
    }

    template <typename T> std::vector<T*> childrenOfType (juce::Component& parent)
    {
        std::vector<T*> out;
        for (auto* c : parent.getChildren()) if (auto* t = dynamic_cast<T*> (c)) out.push_back (t);
        return out;
    }

    /** Renders the editor at 2x, draws numbered call-outs on `marks`, crops to `crop` (editor coordinates). */
    void writeShot (juce::Component& ed, const juce::File& file, const std::vector<juce::Component*>& marks,
                    juce::Rectangle<int> crop = {})
    {
        constexpr float scale = 2.0f;
        auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, scale);
        {
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (scale));
            int n = 0;
            for (auto* c : marks)
            {
                ++n;
                if (c == nullptr) continue;
                const auto r = ed.getLocalArea (c->getParentComponent(), c->getBounds()).toFloat();
                juce::Rectangle<float> dot (r.getX() - 9.0f, r.getY() - 9.0f, 20.0f, 20.0f);
                if (auto* l = dynamic_cast<juce::Label*> (c))   // labels: just after the text, never over it
                {
                    const float textW = juce::GlyphArrangement::getStringWidth (l->getFont(), l->getText().upToFirstOccurrenceOf ("\n", false, false));
                    const float x = l->getJustificationType().testFlags (juce::Justification::horizontallyCentred)
                                        ? r.getCentreX() + textW * 0.5f : r.getX() + (float) l->getBorderSize().getLeft() + textW;
                    dot = { x + 6.0f, r.getY() + juce::jmin (r.getHeight(), 18.0f) * 0.5f - 10.0f, 20.0f, 20.0f };
                }
                g.setColour (juce::Colour (0xffffd23f));
                g.fillEllipse (dot);
                g.setColour (juce::Colour (0xff15101f));
                g.drawEllipse (dot, 1.5f);
                g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
                g.drawText (juce::String (n), dot, juce::Justification::centred);
            }
        }
        if (! crop.isEmpty())
            img = img.getClippedImage ((crop.toFloat() * scale).toNearestInt());
        file.getParentDirectory().createDirectory();
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (img, out);
    }
}

// The steps run on a worker thread while the main thread runs the normal
// message loop (the processor hands finished loads to the message thread).
static int runTests (const juce::File& root)
{
    const double sr = 44100.0;   // ≠ 48 kHz on purpose: exercises resampling + latency compensation
    const int block = 256;

    // The processor remembers folders app-wide; keep the user's own choice.
    const auto prefsFile = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                               .getChildFile ("AtiNAMatiC-Random").getChildFile ("preferences.settings");
    const bool hadPrefs = prefsFile.existsAsFile();
    const auto savedPrefs = prefsFile.loadFileAsString();
    struct RestorePrefs
    {
        std::function<void()> fn;
        ~RestorePrefs() { fn(); }
    } restorePrefs { [&] { if (hadPrefs) prefsFile.replaceWithText (savedPrefs); else prefsFile.deleteFile(); } };

    // A screenshot run that crashed may have left the TONE3000 sign-in parked.
    if (const auto parked = prefsFile.getSiblingFile ("tone3000.session.parked"); parked.existsAsFile())
        parked.moveFileTo (prefsFile.getSiblingFile ("tone3000.session"));

    auto proc = std::make_unique<NAMRandomProcessor>();
    auto& p = *proc;
    p.setPlayConfigDetails (2, 2, sr, block);
    p.prepareToPlay (sr, block);

    std::printf ("\n== Library scan\n");
    using Lib = NAMRandomProcessor::Library;
    // Full-rig folder: two of the captures, copied so it's its own library.
    const auto rigs = root.getChildFile ("rigs");
    rigs.createDirectory();
    for (auto* name : { "BluesJrAmp_VolKnob.json", "fuzz_15.json" })
        root.getChildFile ("amps").getChildFile (name).copyFileTo (rigs.getChildFile (name));
    p.setLibraryDir (Lib::Amps, root.getChildFile ("amps"));
    p.setLibraryDir (Lib::Rigs, rigs);
    p.setLibraryDir (Lib::IRs,  root.getChildFile ("irs"));
    pumpUntil ([&] { return ! p.isScanning(); });
    juce::StringArray ampNames;
    for (const auto& e : *p.bank (Lib::Amps).entries()) ampNames.add (e.file.getFileName());
    std::printf ("  amps: %s\n", ampNames.joinIntoString (", ").toRawUTF8());
    check (p.bank (Lib::Amps).size() == 8, "8 amp models found (5 .nam incl. 2 A2, 3 GuitarML); metadata.json ignored");
    check (p.bank (Lib::IRs).size() == 2, "2 IRs found");
    check (p.bank (Lib::Rigs).size() == 2, "2 full-rig captures found");

    std::printf ("\n== Every model, Amp + Cab mode\n");
    setParam (p, ParamIDs::fullRig, 0.0f);
    p.loadCabFile (root.getChildFile ("irs/DBL.wav"));
    pumpUntil ([&] { return ! p.isBusy(); });
    for (const auto& e : *p.bank (Lib::Amps).entries())
    {
        p.loadAmpFile (e.file);
        pumpUntil ([&] { return ! p.isBusy(); });
        const auto st = play (p, sr, block, 2, 3.0);
        juce::StringArray knobs;
        for (const auto& k : p.ampA().getParams()) knobs.add (k.name);
        // NAMCore's wavenet_a2_max.nam is a generated test fixture with
        // synthetic weights: it diverges, and must be caught and muted.
        const bool expectFault = e.file.getFileName() == "wavenet_a2_max.nam";
        const bool plays = ! p.modelFault() && st.rms > 1.0e-4f;
        check (p.lastLoadError.isEmpty() && p.ampA().isLoaded() && plays != expectFault
                 && st.finite && st.peak <= 1.0f,
               e.file.getFileName() + " [" + AmpModel::formatName (p.ampA().getFormat()) + "]"
                 + "  knobs: " + (knobs.isEmpty() ? juce::String ("-") : knobs.joinIntoString (","))
                 + "  latency " + juce::String (p.getLatencySamples())
                 + "  rms " + juce::String (juce::Decibels::gainToDecibels (st.rms), 1) + " dBFS"
                 + "  peak " + juce::String (st.peak, 2)
                 + "  cpu " + juce::String (st.cpu, 1) + "%"
                 + (st.finite ? "" : "  NON-FINITE")
                 + (p.modelFault() ? "  MODEL FAULT" : "")
                 + (p.lastLoadError.isNotEmpty() ? "  ERR " + p.lastLoadError : juce::String()));
    }

    std::printf ("\n== Non-ASCII file names load (accents, em dash)\n");
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (juce::String::fromUTF8 ("Random \xc3\xbcnic\xc3\xb8" "de"));
        dir.createDirectory();
        const juce::File models[] {
            dir.getChildFile (juce::String::fromUTF8 ("Caf\xc3\xa9 \xe2\x80\x94 A2.nam")),
            dir.getChildFile (juce::String::fromUTF8 ("Bl\xc3\xbc" "es \xe2\x80\x94 GuitarML.json")) };
        root.getChildFile ("amps/a2/6505+ - GREEN - GAIN 5.nam").copyFileTo (models[0]);
        root.getChildFile ("amps/BluesJrAmp_VolKnob.json").copyFileTo (models[1]);
        for (const auto& f : models)
        {
            p.loadAmpFile (f);
            pumpUntil ([&] { return ! p.isBusy(); });
            check (p.lastLoadError.isEmpty() && p.currentAmpAPath == f.getFullPathName(), f.getFileName() + " " + p.lastLoadError);
        }
        dir.deleteRecursively();
    }

    std::printf ("\n== Bad file is reported, previous amp keeps playing\n");
    const auto before = p.currentAmpAPath;
    p.loadAmpFile (root.getChildFile ("amps/metadata.json"));
    pumpUntil ([&] { return ! p.isBusy(); });
    check (p.lastLoadError.isNotEmpty() && p.currentAmpAPath == before && p.ampA().isLoaded(),
           "error: " + p.lastLoadError);

    std::printf ("\n== 25 randomizes, Amp + Cab + all FX, Experimental, chaos 1.0\n");
    setParam (p, ParamIDs::fullRig, 0.0f);
    setParam (p, ParamIDs::allFx, 1.0f);
    setParam (p, ParamIDs::genre, 1.0f);   // last genre = Experimental
    setParam (p, ParamIDs::chaos, 1.0f);
    bool allFinite = true, anyFx = false; float worstPeak = 0.0f; double worstCpu = 0.0;
    for (int i = 0; i < 25; ++i)
    {
        p.randomize();
        pumpUntil ([&] { return ! p.isBusy(); });
        const auto st = play (p, sr, block, 2, 1.0);
        allFinite &= st.finite;
        worstPeak = juce::jmax (worstPeak, st.peak);
        worstCpu = juce::jmax (worstCpu, st.cpu);
        anyFx |= describeFx (p) != "-";
        std::printf ("    #%02d %-28s %-22s rms %6.1f dB  peak %5.2f  fx: %s\n", i + 1,
                     juce::File (p.currentAmpAPath).getFileName().toRawUTF8(),
                     juce::File (p.currentCabPath).getFileName().toRawUTF8(),
                     juce::Decibels::gainToDecibels (st.rms), st.peak, describeFx (p).toRawUTF8());
    }
    check (allFinite, "no NaN / Inf across every roll");
    check (worstPeak <= 1.0f, "output never exceeds 0 dBFS (worst peak " + juce::String (worstPeak, 2) + ")");
    check (anyFx, "FX pedals were rolled");
    std::printf ("  worst CPU (2 amps + full FX, 1 core): %.1f%% of realtime\n", worstCpu);

    std::printf ("\n== Genres pick amps by measured gain\n");
    pumpUntil ([&]
    {
        for (const auto& e : *p.bank (Lib::Amps).entries())
            if (! p.bank (Lib::Amps).gainOf (e.file).valid()) return false;
        return true;
    });
    for (const auto& e : *p.bank (Lib::Amps).entries())
    {
        const auto g = p.bank (Lib::Amps).gainOf (e.file);
        std::printf ("    %.2f..%.2f  %s\n", g.lo, g.hi, e.file.getFileName().toRawUTF8());
    }
    setParam (p, ParamIDs::chaos, 0.0f);
    auto rollGenre = [&] (int index, auto fits)
    {
        setParam (p, ParamIDs::genre, (float) index / (float) (GenreProfiles::all().size() - 1));
        bool ok = true;
        juce::StringArray picked;
        for (int i = 0; i < 8; ++i)
        {
            p.randomize();
            pumpUntil ([&] { return ! p.isBusy(); });
            const auto g = p.bank (Lib::Amps).gainOf (juce::File (p.currentAmpAPath));
            ok &= fits (g);
            picked.addIfNotAlreadyThere (juce::File (p.currentAmpAPath).getFileName());
        }
        check (ok, GenreProfiles::byIndex (index).name + " picked: " + picked.joinIntoString (", "));
    };
    rollGenre (0, [] (const AmpAnalyser::Result& g) { return g.maxScore() >= 0.78f; });   // Metal
    rollGenre (4, [] (const AmpAnalyser::Result& g) { return g.minScore() <= 0.30f; });   // Clean

    std::printf ("\n== Auto Level evens out rigs\n");
    setParam (p, ParamIDs::genre, 3.0f / (float) (GenreProfiles::all().size() - 1));   // Rock
    setParam (p, ParamIDs::chaos, 0.6f);
    setParam (p, ParamIDs::fullRig, 0.0f);
    setParam (p, ParamIDs::allFx, 0.0f);     // the leveller itself, not delay / reverb tails building up
    float quietest = 100.0f, loudest = -100.0f, worstLateShift = 0.0f;
    for (int i = 0; i < 6; ++i)
    {
        p.randomize();
        pumpUntil ([&] { return ! p.isBusy(); });
        play (p, sr, block, 2, 0.35);             // first pick attack: quick estimate
        const float early = juce::Decibels::gainToDecibels (play (p, sr, block, 2, 0.5).rms);
        play (p, sr, block, 2, 1.5);              // gentle refinement
        const float db = juce::Decibels::gainToDecibels (play (p, sr, block, 2, 1.0).rms);
        quietest = juce::jmin (quietest, db); loudest = juce::jmax (loudest, db);
        worstLateShift = juce::jmax (worstLateShift, std::abs (db - early));
        std::printf ("    %-34s correction %+5.1f dB  -> rms %6.1f dB early, %6.1f dB settled\n",
                     juce::File (p.currentAmpAPath).getFileName().toRawUTF8(), p.autoLevelDb(), early, db);
    }
    check (loudest - quietest <= 4.0f, "every rig within 4 dB (spread " + juce::String (loudest - quietest, 1) + " dB)");
    // The first notes already land on the right level: no late jump.
    check (worstLateShift <= 1.5f, "no late jump: settled level within 1.5 dB of the early one (worst " + juce::String (worstLateShift, 1) + " dB)");
    setParam (p, ParamIDs::allFx, 1.0f);

    std::printf ("\n== MIDI footswitch\n");
    {
        const int rollsBefore = p.rollCount();
        juce::AudioBuffer<float> buf (2, block);
        buf.clear();
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 80, 127), 0);
        p.processBlock (buf, midi);
        pumpUntil ([&] { return p.rollCount() != rollsBefore && ! p.isBusy(); });
        const int afterPress = p.rollCount();
        midi.clear();
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 80, 127), 0);   // still held: no second roll
        p.processBlock (buf, midi);
        pumpUntil ([] { return false; }, 300);
        check (afterPress == rollsBefore + 1 && p.rollCount() == afterPress, "CC press rolls once, holding it does not repeat");
    }

    std::printf ("\n== Folders remembered for new instances\n");
    {
        NAMRandomProcessor fresh;
        check (fresh.libraryDir (Lib::Amps) == root.getChildFile ("amps") && fresh.libraryDir (Lib::Rigs) == rigs
                 && fresh.libraryDir (Lib::IRs) == root.getChildFile ("irs"),
               "new instance starts with the last amp, rig + IR folders");
    }

    std::printf ("\n== ALL FX off leaves FX alone\n");
    setParam (p, ParamIDs::allFx, 0.0f);
    const auto fxBefore = describeFx (p);
    p.randomize();
    pumpUntil ([&] { return ! p.isBusy(); });
    check (describeFx (p) == fxBefore, "FX unchanged by randomize (" + fxBefore + ")");
    setParam (p, ParamIDs::allFx, 1.0f);

    std::printf ("\n== Full Rig mode: rig folder only, IR loader left alone\n");
    setParam (p, ParamIDs::fullRig, 1.0f);
    {
        const auto cab = p.currentCabPath;
        bool fxRolled = false, onlyRigs = true;
        for (int i = 0; i < 5; ++i)
        {
            const auto fx = describeFx (p);
            p.randomize();
            pumpUntil ([&] { return ! p.isBusy(); });
            fxRolled |= describeFx (p) != fx;
            onlyRigs &= juce::File (p.currentAmpAPath).isAChildOf (rigs);
        }
        check (onlyRigs, "every capture came from the rig folder");
        check (p.currentCabPath == cab && fxRolled, "cab IR kept over 5 rolls while FX still roll");
    }

    std::printf ("\n== Space IR reverb\n");
    {
        // Without a Space folder, a rolled Space IR falls back to Classic.
        p.setLibraryDir (Lib::Spaces, {});
        pumpUntil ([&] { return ! p.isScanning() && ! p.isBusy(); });
        setParam (p, ParamIDs::genre, 5.0f / (float) (GenreProfiles::all().size() - 1));   // Ambient
        bool anyIrWithoutSpaces = false;
        for (int i = 0; i < 8; ++i)
        {
            p.randomize();
            pumpUntil ([&] { return ! p.isBusy(); });
            anyIrWithoutSpaces |= p.apvts.getRawParameterValue (ParamIDs::revType)->load() > 0.5f;
        }
        check (! anyIrWithoutSpaces, "no Space folder: reverb stays Classic");

        // A 2 s stereo decaying-noise "hall", written as a 24-bit WAV.
        const auto spaces = root.getChildFile ("spaces");
        spaces.createDirectory();
        const auto hall = spaces.getChildFile ("Test Hall.wav");
        if (! hall.existsAsFile())
        {
            juce::AudioBuffer<float> ir (2, 96000);
            juce::Random rnd (7);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < ir.getNumSamples(); ++i)
                    ir.setSample (c, i, (rnd.nextFloat() * 2.0f - 1.0f) * std::exp (-3.0f * (float) i / 48000.0f));
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (hall.createOutputStream().release());
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000.0, 2, 24, {}, 0)))
            {
                os.release();
                w->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
            }
        }
        p.setLibraryDir (Lib::Spaces, spaces);
        pumpUntil ([&] { return ! p.isScanning(); });
        check (p.bank (Lib::Spaces).size() == 1, "1 space IR found");

        bool gotSpace = false, finite = true; float peak = 0.0f;
        for (int i = 0; i < 12 && ! gotSpace; ++i)
        {
            p.randomize();
            pumpUntil ([&] { return ! p.isBusy(); });
            gotSpace = p.apvts.getRawParameterValue (ParamIDs::revType)->load() > 0.5f
                    && p.apvts.getRawParameterValue (ParamIDs::revOn)->load() > 0.5f
                    && p.currentSpacePath == hall.getFullPathName();
            const auto st = play (p, sr, block, 2, 1.0);
            finite &= st.finite;
            peak = juce::jmax (peak, st.peak);
        }
        check (gotSpace, "Ambient rolls load a Space IR into the reverb");
        check (finite && peak <= 1.0f, "Space IR reverb plays clean (peak " + juce::String (peak, 2) + ")");
        setParam (p, ParamIDs::genre, 3.0f / (float) (GenreProfiles::all().size() - 1));   // back to Rock
    }

    std::printf ("\n== Online Random\n");
    setParam (p, ParamIDs::fullRig, 0.0f);
    setParam (p, ParamIDs::online, 1.0f);
    if (! p.tone3000().isSignedIn())
    {
        // Signed out: never opens a browser by itself, just rolls from the folders.
        const int rollsBefore = p.rollCount();
        p.randomize();
        pumpUntil ([&] { return ! p.isBusy() && ! p.isFetchingOnline(); });
        check (p.rollCount() == rollsBefore + 1 && ! p.isFetchingOnline() && ! p.tone3000().isSigningIn()
                 && juce::File (p.currentAmpAPath).isAChildOf (root.getChildFile ("amps")),
               "signed out: rolls from the local folders, no browser");
    }
    else
    {
        // Signed in (real account on this machine): one real online roll.
        p.randomize();
        pumpUntil ([&] { return ! p.isFetchingOnline() && ! p.isBusy(); }, 90000);
        std::printf ("    %s\n", p.onlineStatus().toRawUTF8());
        check (juce::File (p.currentAmpAPath).isAChildOf (OnlineRoller::cacheDir()) && p.ampA().isLoaded(),
               "signed in: a TONE3000 capture was downloaded and loaded");
    }
    setParam (p, ParamIDs::online, 0.0f);

    std::printf ("\n== Locks\n");
    setParam (p, ParamIDs::fullRig, 0.0f);
    setParam (p, ParamIDs::lockGain, 1.0f);
    setParam (p, ParamIDs::lockCab, 1.0f);
    setParam (p, ParamIDs::lockFx, 1.0f);
    {
        const auto amp = p.currentAmpAPath, cab = p.currentCabPath, fx = describeFx (p);
        const float g = p.apvts.getRawParameterValue (ParamIDs::gain)->load();
        for (int i = 0; i < 5; ++i) { p.randomize(); pumpUntil ([&] { return ! p.isBusy(); }); }
        check (p.currentAmpAPath == amp && p.currentCabPath == cab && describeFx (p) == fx
                 && p.apvts.getRawParameterValue (ParamIDs::gain)->load() == g,
               "Gain / Cab / FX locks hold over 5 rolls");
    }
    for (auto* id : { ParamIDs::lockGain, ParamIDs::lockCab, ParamIDs::lockFx }) setParam (p, id, 0.0f);

    std::printf ("\n== Undo / redo\n");
    {
        juce::String ampA, ampB;
        juce::ValueTree snapA;
        for (int tries = 0; tries < 10 && ampB == ampA; ++tries)
        {
            ampA  = p.currentAmpAPath;
            snapA = p.captureSnapshot();
            p.randomize(); pumpUntil ([&] { return ! p.isBusy(); });
            ampB = p.currentAmpAPath;
        }
        const float chaosBefore = p.apvts.getRawParameterValue (ParamIDs::chaos)->load();
        p.undo(); pumpUntil ([&] { return ! p.isBusy(); });
        check (p.currentAmpAPath == ampA && p.captureSnapshot().isEquivalentTo (snapA), "undo restores previous amp + sound");
        check (p.apvts.getRawParameterValue (ParamIDs::chaos)->load() == chaosBefore, "undo leaves chaos / controls alone");
        p.redo(); pumpUntil ([&] { return ! p.isBusy(); });
        check (p.currentAmpAPath == ampB, "redo returns to the later amp");
    }

    std::printf ("\n== Rerolling one pedal\n");
    {
        const float reverbOn = p.apvts.getRawParameterValue (ParamIDs::revOn)->load();
        const auto amp = p.currentAmpAPath;
        p.rerollFx (FxBlocks::Delay);
        check (p.apvts.getRawParameterValue (ParamIDs::dlyOn)->load() > 0.5f
                 && p.apvts.getRawParameterValue (ParamIDs::revOn)->load() == reverbOn
                 && p.currentAmpAPath == amp, "delay re-rolled and on, everything else untouched");
    }

    std::printf ("\n== State save / restore into a new instance\n");
    {
        juce::MemoryBlock state;
        p.getStateInformation (state);
        NAMRandomProcessor q;
        q.setPlayConfigDetails (2, 2, sr, block);
        q.prepareToPlay (sr, block);
        q.setStateInformation (state.getData(), (int) state.getSize());
        check (q.currentAmpAPath == p.currentAmpAPath && q.currentCabPath == p.currentCabPath
                 && q.captureSnapshot().isEquivalentTo (p.captureSnapshot())
                 && q.ampA().isLoaded() && q.getLatencySamples() == p.getLatencySamples(),
               "same amp, cab, sound and latency after restore (loaded synchronously)");
        const auto st = play (q, sr, block, 2, 1.0);
        check (st.finite && st.rms > 1.0e-4f, "restored instance plays");
        pumpUntil ([&] { return ! q.isScanning(); });
    }

    std::printf ("\n== Mono in / mono out, and an oversized host block\n");
    {
        NAMRandomProcessor m;
        m.setPlayConfigDetails (1, 1, sr, block);
        m.prepareToPlay (sr, block);
        m.loadAmpFile (root.getChildFile ("amps/sub/wavenet.nam"));
        pumpUntil ([&] { return ! m.isBusy(); });
        auto st = play (m, sr, block, 1, 1.0);
        check (st.finite && st.rms > 1.0e-4f, "mono → mono plays");
        st = play (m, sr, block * 4 + 17, 1, 1.0);
        check (st.finite && st.rms > 1.0e-4f, "block of 1041 samples (> prepared 256) is chunked, not passed through");
        pumpUntil ([&] { return ! m.isScanning(); });
    }

    pumpUntil ([&] { return ! p.isBusy() && ! p.isScanning(); });

    proc.reset();

    // RANDOM_SCREENSHOTS=<dir>: render every state the manual shows.
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("RANDOM_SCREENSHOTS", {}); shotDir.isNotEmpty())
    {
        const juce::File dir (shotDir);

        // Docs show the signed-out look: park this machine's TONE3000 sign-in
        // while the instance is built (it reads the file once, on construction).
        const auto cred = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                              .getChildFile ("AtiNAMatiC-Random").getChildFile ("tone3000.session");
        const auto parked = cred.getSiblingFile ("tone3000.session.parked");
        if (cred.existsAsFile()) cred.moveFileTo (parked);
        auto shotProc = std::make_unique<NAMRandomProcessor>();
        if (parked.existsAsFile()) parked.moveFileTo (cred);

        auto& q = *shotProc;
        q.setPlayConfigDetails (2, 2, sr, block);
        q.prepareToPlay (sr, block);
        pumpUntil ([&] { return ! q.isScanning() && ! q.isBusy(); });
        setParam (q, ParamIDs::genre, 3.0f / (float) (GenreProfiles::all().size() - 1));   // Rock
        setParam (q, ParamIDs::fullRig, 0.0f);
        setParam (q, ParamIDs::allFx, 1.0f);
        q.loadAmpFile (root.getChildFile ("amps/BluesJrAmp_VolKnob.json"));   // conditioned: shows a model knob
        pumpUntil ([&] { return ! q.isBusy(); });
        q.loadCabFile (root.getChildFile ("irs/DBL.wav"));
        pumpUntil ([&] { return ! q.isBusy(); });
        for (auto* id : { ParamIDs::drvOn, ParamIDs::dlyOn, ParamIDs::revOn }) setParam (q, id, 1.0f);
        setParam (q, ParamIDs::revType, 0.0f);

        std::unique_ptr<juce::AudioProcessorEditor> ed;
        onMessageThread ([&] { ed.reset (q.createEditor()); ed->setVisible (true); ed->resized(); });
        auto settle = [] { pumpUntil ([] { return false; }, 400); };   // editor timers refresh states
        auto shot = [&] (const char* name, std::function<std::vector<juce::Component*> (juce::Component&)> marks = {},
                         std::function<juce::Rectangle<int> (juce::Component&)> crop = {})
        {
            settle();
            onMessageThread ([&]
            {
                writeShot (*ed, dir.getChildFile (name), marks ? marks (*ed) : std::vector<juce::Component*> {},
                           crop ? crop (*ed) : juce::Rectangle<int> {});
            });
            std::printf ("  screenshot %s\n", name);
        };
        auto fxPanel = [] (juce::Component& e)
        {
            const auto* allFx = findByText (e, "ALL FX");
            return juce::Rectangle<int> (allFx->getX() - 14, allFx->getY() - 12, e.getWidth() - allFx->getX() + 10, e.getHeight() - 28 - allFx->getY() + 10);
        };

        shot ("main.png");
        shot ("main-annotated.png", [] (juce::Component& e)
        {
            auto chips = childrenOfType<FxChip> (e);
            juce::Component* status = nullptr;
            for (auto* l : childrenOfType<juce::Label> (e))
                if (l->getBottom() > e.getHeight() - 30 && l->getX() < 20) status = l;
            return std::vector<juce::Component*> {
                findByText (e, "AMP + CAB"),  findByText (e, "Amp Folder"), findByText (e, "Undo"),
                findByText (e, "Save"),       findByText (e, "Auto Level"), findByText (e, "CHAOS"),
                findByText (e, "RANDOMIZE"),  findByText (e, "ONLINE"),     findByText (e, "Genre"),
                findByText (e, "Lock"),       findByText (e, "TIGHT"),      findByText (e, "MODEL"),
                findByText (e, "ALL FX"),     chips.empty() ? nullptr : chips.front(), status };
        });

        setParam (q, ParamIDs::fullRig, 1.0f);
        shot ("full-rig.png");
        setParam (q, ParamIDs::fullRig, 0.0f);

        // Reverb as Space IR, with its pedal selected.
        for (int i = 0; i < 30 && ! (q.apvts.getRawParameterValue (ParamIDs::revType)->load() > 0.5f && q.currentSpacePath.isNotEmpty()); ++i)
        {
            q.rerollFx (FxBlocks::Reverb);
            pumpUntil ([&] { return ! q.isBusy(); });
        }
        onMessageThread ([&] { if (auto chips = childrenOfType<FxChip> (*ed); chips.size() > FxBlocks::Reverb) chips[FxBlocks::Reverb]->onSelect(); });
        shot ("fx-space-ir.png", {}, fxPanel);
        onMessageThread ([&] { if (auto chips = childrenOfType<FxChip> (*ed); ! chips.empty()) chips.front()->onSelect(); });
        shot ("fx-drive.png", {}, fxPanel);

        setParam (q, ParamIDs::allFx, 0.0f);
        shot ("fx-all-off.png", {}, fxPanel);
        setParam (q, ParamIDs::allFx, 1.0f);

        setParam (q, ParamIDs::online, 1.0f);
        shot ("online.png");
        check (! q.tone3000().isSigningIn(), "ONLINE switched on by a session / automation never opens the browser");
        setParam (q, ParamIDs::online, 0.0f);

        onMessageThread ([&] { ed.reset(); });
        shotProc.reset();

        // The standalone's SETTINGS window, on this machine's default audio device
        onMessageThread ([&]
        {
            juce::AudioDeviceManager dm;
            dm.initialiseWithDefaultDevices (2, 2);
            juce::Value muteInput (false);
            atij::AudioSettingsPanel panel (dm, randomSettingsStyle(), 2, 2, true, &muteInput, randomInputSwitchLabel());
            panel.setVisible (true);
            writeShot (panel, dir.getChildFile ("settings.png"), {});
            dm.closeAudioDevice();
        });
        std::printf ("  screenshot settings.png\n");
    }
    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("usage: RandomSmokeTest <libraryRoot>\n"); return 2; }
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI juceInit;
    if (juce::String (argv[1]) == "--analyse" && argc > 2)
    {
        // Prints each model's gain score — used to calibrate the genre windows.
        for (const auto& e : juce::RangedDirectoryIterator (juce::File (juce::String::fromUTF8 (argv[2])), true, "*.nam;*.json;*.aidax"))
        {
            if (! AmpModel::isModelFile (e.getFile())) continue;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto r = AmpAnalyser::analyse (e.getFile());
            std::printf ("%5.2f %5.2f  %5.0f ms  %s\n", r.lo, r.hi, juce::Time::getMillisecondCounterHiRes() - t0,
                         e.getFile().getFileName().toRawUTF8());
            if (! r.valid())
            {
                AmpModel m;
                m.prepare (48000.0, 480);
                m.load (e.getFile());
                std::printf ("             load error: %s\n", m.lastError().toRawUTF8());
            }
        }
        return 0;
    }
    const juce::File root (juce::String::fromUTF8 (argv[1]));
    int result = 1;
    std::thread worker ([&]
    {
        result = runTests (root);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    worker.join();
    return result;
}
