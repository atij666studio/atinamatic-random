// The standalone's SETTINGS window in AtiNAMatiC-Random's colours (shared by the editor and the manual's screenshot).
#pragma once
#include "AtijAudioSettings.h"
#include "PluginLookAndFeel.h"

inline atij::SettingsStyle randomSettingsStyle()
{
    return { juce::Colour (col::header), juce::Colour (col::bg1), juce::Colour (col::accentLo),
             juce::Colour (col::textDim), juce::Colour (0xff4cc27a), juce::Colour (0xffe0a040),
             juce::Colour (col::textFaint),
             [] (float s) { return juce::Font (juce::FontOptions (s).withStyle ("Bold")); },
             [] (float s) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), s, juce::Font::plain)); },
             [] (float s) { return juce::Font (juce::FontOptions (s)); } };
}

inline const char* randomInputSwitchLabel() { return "Hear the guitar input (turn it off if you play through another app)"; }
