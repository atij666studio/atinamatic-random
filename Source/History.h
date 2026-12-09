// =============================================================================
//  History.h — bounded undo stack of sound snapshots (32 by default).
// =============================================================================
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <deque>

class HistoryStack
{
public:
    explicit HistoryStack (int maxSteps = 32) : max_ (maxSteps) {}

    void push (juce::ValueTree v)
    {
        if (! v.isValid()) return;
        // Avoid duplicate consecutive pushes.
        if (! stack_.empty() && stack_.back().isEquivalentTo (v)) return;
        stack_.push_back (std::move (v));
        while ((int) stack_.size() > max_) stack_.pop_front();
        redo_.clear(); // new action invalidates redo history
    }

    bool canUndo() const noexcept { return stack_.size() > 1; }
    bool canRedo() const noexcept { return ! redo_.empty(); }

    juce::ValueTree undo()
    {
        if (! canUndo()) return {};
        redo_.push_back (stack_.back());
        stack_.pop_back();
        return stack_.back().createCopy();
    }

    juce::ValueTree redo()
    {
        if (! canRedo()) return {};
        auto v = redo_.back();
        redo_.pop_back();
        stack_.push_back (v);
        while ((int) stack_.size() > max_) stack_.pop_front();
        return v.createCopy();
    }

    void clear() { stack_.clear(); redo_.clear(); }
    int size() const noexcept { return (int) stack_.size(); }

private:
    int max_;
    std::deque<juce::ValueTree> stack_;
    std::deque<juce::ValueTree> redo_;
};
