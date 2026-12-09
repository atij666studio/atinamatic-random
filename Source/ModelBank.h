// =============================================================================
//  ModelBank.h — scans a directory tree for amp models (.nam,
//  GuitarML / AIDA-X .json, .aidax) or cab IRs (.wav / .aif / .aiff / .flac) and
//  holds the metadata the randomizer matches genre keywords against.
//
//  scan() runs on the background loader thread and publishes a new,
//  immutable list in one swap, so readers never see a half-built bank.
//
//  Amp banks also measure every model's real gain (AmpAnalyser) on a
//  low-priority thread, caching results in <UserAppData>/AtiNAMatiC-Random/
//  amp-gain-cache.tsv so each file is only ever measured once.
// =============================================================================
#pragma once
#include <juce_core/juce_core.h>
#include "AmpAnalyser.h"
#include <map>
#include <memory>
#include <vector>

struct ModelEntry
{
    juce::File file;
    juce::String pathLower;   // pre-lowered for keyword matching
};

class ModelBank
{
public:
    enum class Kind { Amps, IRs };
    using Entries = std::vector<ModelEntry>;

    explicit ModelBank (Kind k) : kind_ (k)
    {
        if (kind_ == Kind::Amps) analyser_ = std::make_unique<Analyser> (*this);
    }
    ~ModelBank() { analyser_.reset(); }

    static bool isIrFile (const juce::File& f) { return f.hasFileExtension ("wav;aif;aiff;flac"); }
    bool accepts (const juce::File& f) const   { return kind_ == Kind::Amps ? AmpModel::isModelFile (f) : isIrFile (f); }

    void scan (const juce::File& root)
    {
        auto next = std::make_shared<Entries>();
        if (root.isDirectory())
        {
            const auto pattern = kind_ == Kind::Amps ? "*.nam;*.json;*.aidax" : "*.wav;*.aif;*.aiff;*.flac";
            for (const auto& entry : juce::RangedDirectoryIterator (root, true, pattern, juce::File::findFiles))
                if (accepts (entry.getFile()))
                    next->push_back ({ entry.getFile(), entry.getFile().getFullPathName().toLowerCase() });
        }
        {
            const juce::SpinLock::ScopedLockType sl (lock_);
            entries_ = std::move (next);
        }
        if (analyser_ != nullptr) analyser_->notify();
    }

    std::shared_ptr<const Entries> entries() const
    {
        const juce::SpinLock::ScopedLockType sl (lock_);
        return entries_;
    }

    int size() const { return (int) entries()->size(); }

    /** Measured gain of an amp model; invalid until it has been analysed. */
    AmpAnalyser::Result gainOf (const juce::File& f) const
    {
        const juce::ScopedLock sl (gainLock_);
        const auto it = gains_.find (f.getFullPathName());
        return it != gains_.end() ? it->second.result : AmpAnalyser::Result {};
    }

    /** Models still waiting to be analysed (0 when done). */
    int pendingAnalysis() const noexcept { return pending_.load(); }

    /** Indices matching any `prefer` keyword and none of `avoid`. Falls back
        to everything not avoided (or everything) so a roll always picks
        *something*. */
    static std::vector<int> filtered (const Entries& e, const juce::StringArray& prefer, const juce::StringArray& avoid)
    {
        auto matchesAny = [] (const juce::String& path, const juce::StringArray& kws)
        {
            for (const auto& kw : kws)
                if (kw.isNotEmpty() && path.contains (kw)) return true;
            return false;
        };

        std::vector<int> survivors, preferred;
        for (int i = 0; i < (int) e.size(); ++i)
            if (! matchesAny (e[(size_t) i].pathLower, avoid)) survivors.push_back (i);
        if (survivors.empty())
            for (int i = 0; i < (int) e.size(); ++i) survivors.push_back (i);

        for (int i : survivors)
            if (matchesAny (e[(size_t) i].pathLower, prefer)) preferred.push_back (i);
        return preferred.empty() ? survivors : preferred;
    }

private:
    struct CachedGain
    {
        AmpAnalyser::Result result;
        juce::int64 size = 0, modified = 0;
        bool matches (const juce::File& f) const { return f.getSize() == size && f.getLastModificationTime().toMilliseconds() == modified; }
    };

    class Analyser : public juce::Thread
    {
    public:
        explicit Analyser (ModelBank& b) : juce::Thread ("Random amp analyser"), bank_ (b)
        {
            startThread (juce::Thread::Priority::background);
        }
        ~Analyser() override { stopThread (5000); }

        void run() override
        {
            bank_.loadCache();
            while (! threadShouldExit())
            {
                const auto list = bank_.entries();
                int todo = 0;
                for (const auto& e : *list)
                    if (! bank_.isAnalysed (e.file)) ++todo;
                bank_.pending_ = todo;

                int sinceSave = 0;
                for (const auto& e : *list)
                {
                    if (threadShouldExit() || bank_.entries() != list) break;   // rescanned: start over
                    if (bank_.isAnalysed (e.file)) continue;
                    CachedGain g;
                    g.size     = e.file.getSize();
                    g.modified = e.file.getLastModificationTime().toMilliseconds();
                    g.result   = AmpAnalyser::analyse (e.file);
                    if (! g.result.valid()) g.result = { 0.5f, 0.5f };          // unmeasurable: treat as neutral
                    {
                        const juce::ScopedLock sl (bank_.gainLock_);
                        bank_.gains_[e.file.getFullPathName()] = g;
                    }
                    --bank_.pending_;
                    if (++sinceSave >= 10) { bank_.saveCache(); sinceSave = 0; }
                }
                if (sinceSave > 0) bank_.saveCache();
                if (bank_.entries() == list)
                {
                    bank_.pending_ = 0;
                    wait (-1);
                }
            }
        }

    private:
        ModelBank& bank_;
    };

    static juce::File cacheFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AtiNAMatiC-Random").getChildFile ("amp-gain-cache.tsv");
    }

    bool isAnalysed (const juce::File& f) const
    {
        const juce::ScopedLock sl (gainLock_);
        const auto it = gains_.find (f.getFullPathName());
        return it != gains_.end() && it->second.matches (f);
    }

    // One tab-separated line per model: scoreAtKnobMin, scoreAtKnobMax, size, modifiedMs, path
    void loadCache()
    {
        const juce::ScopedLock fl (cacheFileLock());
        juce::StringArray lines;
        cacheFile().readLines (lines);
        const juce::ScopedLock sl (gainLock_);
        for (const auto& line : lines)
        {
            const auto t = juce::StringArray::fromTokens (line, "\t", {});
            if (t.size() != 5) continue;
            CachedGain g;
            g.result   = { t[0].getFloatValue(), t[1].getFloatValue() };
            g.size     = t[2].getLargeIntValue();
            g.modified = t[3].getLargeIntValue();
            gains_.emplace (t[4], g);
        }
    }

    // Amp and Full Rig banks (and other instances) share the file: merge in
    // whatever the others saved first, so nobody drops their results.
    static juce::CriticalSection& cacheFileLock() { static juce::CriticalSection l; return l; }

    void saveCache()
    {
        const juce::ScopedLock fl (cacheFileLock());
        loadCache();   // emplace keeps our own (newer) entries
        juce::String out;
        {
            const juce::ScopedLock sl (gainLock_);
            for (const auto& [path, g] : gains_)
                out << juce::String (g.result.lo, 3) << '\t' << juce::String (g.result.hi, 3) << '\t'
                    << g.size << '\t' << g.modified << '\t' << path << '\n';
        }
        const auto f = cacheFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText (out);
    }

    Kind kind_;
    mutable juce::SpinLock lock_;
    std::shared_ptr<const Entries> entries_ { std::make_shared<Entries>() };

    mutable juce::CriticalSection gainLock_;
    std::map<juce::String, CachedGain> gains_;
    std::atomic<int> pending_ { 0 };
    std::unique_ptr<Analyser> analyser_;    // last: stopped before the rest is destroyed
};
