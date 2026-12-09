// =============================================================================
//  OnlineRoller.h — Online Random: fills a rolled RigPatch with a random
//  capture (in Amp + Cab mode also a cab IR, and a Space IR when the reverb
//  rolled as Space IR) straight from TONE3000.
//
//  Runs on its own thread; only the newest request matters. Per roll:
//    1. pick a random tone from a cached search (the search endpoint is
//       heavily rate-limited, so each search page is reused for many rolls),
//       using the genre's keywords and a random sort / architecture;
//    2. pick a random model of that tone and download it into the cache
//       (<UserAppData>/AtiNAMatiC-Random/TONE3000), unless already there;
//    3. measure its gain and keep it only if it fits the genre (3 tries).
//  Anything that fails falls back to the local roll, with a status message.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include "Tone3000.h"
#include "Randomizer.h"
#include "AmpModel.h"
#include <map>
#include <optional>
#include <random>

class OnlineRoller : private juce::Thread
{
public:
    struct Request
    {
        RigPatch patch;              // the local roll: params + local fallback files
        const GenreProfile* genre = nullptr;
        float chaos = 0.35f;
        bool fullRig = false;        // amp-cab captures instead of amp captures
        bool wantAmp = true, wantCab = false, wantSpace = false;
    };

    /** deliver() is called on this thread with the finished patch. */
    OnlineRoller (Tone3000& api, std::function<void (RigPatch)> deliver)
        : juce::Thread ("Online Random"), api_ (api), deliver_ (std::move (deliver))
    {
        startThread (juce::Thread::Priority::low);
    }
    ~OnlineRoller() override { stopThread (20000); }

    void request (Request r)
    {
        { const juce::ScopedLock sl (lock_); pending_ = std::move (r); }
        fetching_ = true;
        notify();
    }

    bool isFetching() const noexcept { return fetching_.load(); }
    juce::String status() const { const juce::ScopedLock sl (lock_); return status_; }

    static juce::File cacheDir()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AtiNAMatiC-Random").getChildFile ("TONE3000");
    }

private:
    struct Pick { juce::File file; juce::String label; };

    void run() override
    {
        while (! threadShouldExit())
        {
            std::optional<Request> job;
            {
                const juce::ScopedLock sl (lock_);
                job = std::move (pending_);
                pending_.reset();
            }
            if (! job.has_value()) { fetching_ = false; wait (-1); continue; }

            auto& r = *job;
            juce::String error, label;
            if (r.wantAmp)
            {
                if (auto pick = pickAmp (r, error); pick.file.existsAsFile())
                {
                    r.patch.setAmps = true;
                    r.patch.ampA = pick.file;
                    r.patch.ampB = juce::File();
                    r.patch.set (ParamIDs::ampMix, 0.0f);
                    label = pick.label;
                }
            }
            if (r.wantCab && error.isEmpty() && ! superseded())
            {
                if (auto pick = pickFile (query (r.genre->cabKeywords), "cab", "ir", ".wav", error); pick.file.existsAsFile())
                {
                    r.patch.setCab = true;
                    r.patch.cab = pick.file;
                    label << (label.isEmpty() ? "" : " + ") << pick.label;
                }
            }
            if (r.wantSpace && error.isEmpty() && ! superseded())
            {
                if (auto pick = pickFile ({}, "space", "ir", ".wav", error); pick.file.existsAsFile())
                {
                    r.patch.setSpace = true;
                    r.patch.space = pick.file;
                    label << (label.isEmpty() ? "" : " + ") << pick.label;
                }
            }
            if (superseded()) continue;   // the user rolled again meanwhile

            setStatus (error.isNotEmpty() ? "Online failed (" + error + "), rolled from your folders"
                                          : "TONE3000: " + label);
            deliver_ (std::move (r.patch));
        }
    }

    bool superseded() const
    {
        const juce::ScopedLock sl (lock_);
        return pending_.has_value() || threadShouldExit();
    }

    void setStatus (const juce::String& s) { const juce::ScopedLock sl (lock_); status_ = s; }

    Pick pickAmp (const Request& r, juce::String& error)
    {
        const float widen = 0.25f * r.chaos;
        const float lo = juce::jmax (0.0f, r.genre->ampGainMin - widen), hi = juce::jmin (1.0f, r.genre->ampGainMax + widen);
        const juce::String gear = r.fullRig ? "amp-cab" : "amp";

        Pick best; float bestMiss = 2.0f;
        for (int attempt = 0; attempt < 3 && ! superseded(); ++attempt)
        {
            setStatus (juce::String::fromUTF8 ("Fetching from TONE3000\xe2\x80\xa6"));
            auto pick = pickFile (query (r.genre->ampKeywords), gear, "nam", ".nam", error);
            if (! pick.file.existsAsFile()) { if (error.isEmpty()) continue; break; }
            if (! AmpModel::isModelFile (pick.file)) { pick.file.deleteFile(); continue; }

            const auto g = gainOf (pick.file);
            const float miss = juce::jmax (0.0f, lo - g.maxScore(), g.minScore() - hi);
            if (miss < bestMiss) { best = pick; bestMiss = miss; }
            if (miss <= 0.0f) break;   // fits the genre
        }
        if (best.file.existsAsFile()) error.clear();
        return best;
    }

    /** A random query from the genre's keywords, sometimes none (just a genre-free browse). */
    juce::String query (const juce::StringArray& words)
    {
        if (words.isEmpty() || uniform() < 0.25f) return {};
        return words[std::uniform_int_distribution<int> (0, words.size() - 1) (rng_)];
    }

    Pick pickFile (const juce::String& q, const juce::String& gear, const juce::String& format,
                   const juce::String& ext, juce::String& error)
    {
        const juce::String arch = (format == "nam" && uniform() < 0.5f) ? "2" : "";
        const auto key = gear + "|" + format + "|" + q + "|" + arch;
        auto& pool = pools_[key];

        // Refill from a random page now and then, so the pool keeps changing.
        if (pool.tones.isEmpty() || (uniform() < 0.15f && pool.searches < 20))
        {
            static const char* sorts[] { "trending", "downloads-all-time", "newest", "best-match" };
            const juce::String sort = sorts[std::uniform_int_distribution<int> (0, q.isEmpty() ? 2 : 3) (rng_)];   // best-match needs a query
            const int page = std::uniform_int_distribution<int> (1, juce::jmin (pool.totalPages, 20)) (rng_);
            juce::Array<Tone3000::Tone> found;
            int total = 1;
            if (! api_.search (q, gear, format, arch, sort, page, found, total, error))
                return {};
            ++pool.searches;
            pool.totalPages = total;
            for (const auto& t : found)
            {
                pool.tones.addIfNotAlreadyThere (t.id);
                pool.byId[t.id] = t;
            }
            if (pool.tones.isEmpty()) { error = "no TONE3000 results for \"" + q + "\""; return {}; }
        }

        const auto tone = pool.byId[pool.tones[std::uniform_int_distribution<int> (0, pool.tones.size() - 1) (rng_)]];
        juce::Array<Tone3000::Model> models;
        if (! api_.listModels (tone.id, arch, models, error)) return {};
        if (models.isEmpty()) { pool.tones.removeFirstMatchingValue (tone.id); return {}; }
        const auto m = models[std::uniform_int_distribution<int> (0, models.size() - 1) (rng_)];

        const auto name = juce::File::createLegalFileName (tone.title + (models.size() > 1 ? " - " + m.name : juce::String())).substring (0, 120)
                          + " [" + juce::String (tone.id) + "-" + juce::String (m.id) + "]" + ext;
        const auto file = cacheDir().getChildFile (name);
        if (! file.existsAsFile())
        {
            setStatus (juce::String::fromUTF8 ("Downloading \xe2\x80\x9c") + tone.title + juce::String::fromUTF8 ("\xe2\x80\x9d\xe2\x80\xa6"));
            if (! api_.download (m.url, file, error)) return {};
        }
        return { file, tone.title + (tone.user.isNotEmpty() ? " by " + tone.user : juce::String()) };
    }

    AmpAnalyser::Result gainOf (const juce::File& f)
    {
        auto it = gains_.find (f.getFullPathName());
        if (it == gains_.end())
        {
            auto g = AmpAnalyser::analyse (f);
            if (! g.valid()) g = { 0.5f, 0.5f };
            it = gains_.emplace (f.getFullPathName(), g).first;
        }
        return it->second;
    }

    float uniform() { return std::uniform_real_distribution<float> (0.0f, 1.0f) (rng_); }

    struct Pool
    {
        juce::Array<int> tones;
        std::map<int, Tone3000::Tone> byId;
        int totalPages = 1, searches = 0;
    };

    Tone3000& api_;
    std::function<void (RigPatch)> deliver_;
    mutable juce::CriticalSection lock_;
    std::optional<Request> pending_;
    juce::String status_;
    std::atomic<bool> fetching_ { false };

    // Worker-thread only.
    std::map<juce::String, Pool> pools_;
    std::map<juce::String, AmpAnalyser::Result> gains_;
    std::mt19937 rng_ { std::random_device{}() };
};
