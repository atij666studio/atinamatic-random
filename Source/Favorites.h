// =============================================================================
//  Favorites.h — XML-backed list of saved sound snapshots persisted
//  under <UserAppData>/AtiNAMatiC-Random/favorites.xml
// =============================================================================
#pragma once
#include <juce_data_structures/juce_data_structures.h>

class Favorites
{
public:
    Favorites()
    {
        file_ = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("AtiNAMatiC-Random").getChildFile ("favorites.xml");
        load();
    }

    void add (const juce::String& name, juce::ValueTree state)
    {
        if (! state.isValid()) return;
        load();   // another plugin instance may have changed the file
        juce::ValueTree fav ("Favorite");
        fav.setProperty ("name", name, nullptr);
        fav.setProperty ("ts", (juce::int64) juce::Time::currentTimeMillis(), nullptr);
        fav.appendChild (state.createCopy(), nullptr);
        root_.appendChild (fav, nullptr);
        save();
    }

    int size() const { return root_.getNumChildren(); }
    juce::String nameAt (int i) const { return root_.getChild (i).getProperty ("name").toString(); }
    juce::ValueTree stateAt (int i) const
    {
        auto fav = root_.getChild (i);
        return fav.getNumChildren() > 0 ? fav.getChild (0) : juce::ValueTree();
    }
    void removeAt (int i) { root_.removeChild (i, nullptr); save(); }
    void reload() { load(); }

private:
    void load()
    {
        root_ = juce::ValueTree ("Favorites");
        if (! file_.existsAsFile()) return;
        if (auto xml = juce::XmlDocument::parse (file_))
        {
            auto v = juce::ValueTree::fromXml (*xml);
            if (v.isValid()) root_ = v;
        }
    }
    void save()
    {
        file_.getParentDirectory().createDirectory();
        if (auto xml = root_.createXml()) xml->writeTo (file_);
    }

    juce::File file_;
    juce::ValueTree root_;
};
