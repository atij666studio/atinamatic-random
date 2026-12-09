// =============================================================================
//  PluginEditor.h
// =============================================================================
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginLookAndFeel.h"

class NAMRandomEditor : public juce::AudioProcessorEditor,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    explicit NAMRandomEditor (NAMRandomProcessor&);
    ~NAMRandomEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver_ = true;  repaint(); }
    void fileDragExit  (const juce::StringArray&) override           { dragOver_ = false; repaint(); }
    void filesDropped  (const juce::StringArray&, int, int) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    using SAtt  = APVTS::SliderAttachment;
    using BAtt  = APVTS::ButtonAttachment;
    using CAtt  = APVTS::ComboBoxAttachment;
    using Library = NAMRandomProcessor::Library;

    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<SAtt> att;
    };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& label, const char* paramId, const juce::String& tooltip);
    void onRandomize();
    void onSaveFavorite();
    void showFavoritesMenu();
    void showFolderMenu (Library);
    void chooseFolder (Library);
    void selectFx (int block);
    void refreshModelKnobs();
    void refreshStatus();
    void saveStandaloneState();
    void signInToTone3000();
    void showTone3000Menu();
    void openAudioSettings();

    NAMRandomProcessor& proc_;
    PluginLookAndFeel laf_;

    TitleBadge   titleBadge_;
    AboutOverlay aboutOverlay_;

    // ----- Standalone only: the shared ATIJ STUDIO audio SETTINGS window -----
    juce::TextButton settingsBtn_ { "SETTINGS" };
    juce::Component::SafePointer<juce::DialogWindow> settingsWindow_;

    // ----- Rig mode -----
    juce::TextButton ampCabBtn_ { "AMP + CAB" }, fullRigBtn_ { "FULL RIG" };
    juce::TextButton fxPowerBtn_ { "ALL FX: ON" };     // FX-strip master switch, independent of the rig mode
    std::unique_ptr<juce::ParameterAttachment> rigAtt_, fxPowerAtt_;

    // ----- Big chaos knob + randomize -----
    juce::Slider chaos_;
    std::unique_ptr<SAtt> chaosAtt_;
    juce::Label chaosLbl_, chaosScaleLbl_;
    juce::TextButton randomizeBtn_ { "RANDOMIZE" };

    // ----- Online Random (TONE3000) -----
    juce::TextButton onlineBtn_ { "ONLINE" }, t3kBtn_ { "TONE3000" };
    std::unique_ptr<juce::ParameterAttachment> onlineAtt_;
    juce::String onlineMsg_;     // sign-in result, shown in the status bar

    // ----- Genre + dice -----
    juce::ComboBox genre_, dice_;
    std::unique_ptr<CAtt> genreAtt_, diceAtt_;
    juce::Label genreLbl_, diceLbl_;

    // ----- Lock toggles -----
    juce::ToggleButton lkGain_ { "Gain" }, lkEQ_ { "EQ" }, lkCab_ { "Cab" }, lkGate_ { "Gate" }, lkFx_ { "FX" };
    std::unique_ptr<BAtt> lkGainAtt_, lkEQAtt_, lkCabAtt_, lkGateAtt_, lkFxAtt_;
    juce::Label lockLbl_;

    // ----- Amp tone knobs, model knobs, FX -----
    std::array<Knob, 9> tone_;
    std::array<Knob, ParamIDs::kNumModelKnobs> model_;
    juce::Label modelLbl_;

    std::array<std::unique_ptr<FxChip>, FxBlocks::Count> chips_;
    std::array<std::unique_ptr<juce::ParameterAttachment>, FxBlocks::Count> chipAtts_;
    std::array<Knob, 4> fxKnob_;
    juce::ComboBox fxType_;
    std::unique_ptr<CAtt> fxTypeAtt_;
    juce::Label fxLbl_;
    int selectedFx_ { 0 };

    // ----- Toolbar -----
    juce::TextButton undoBtn_ { "Undo" };
    juce::TextButton redoBtn_ { "Redo" };
    juce::TextButton favBtn_     { juce::String::fromUTF8 ("Save \xe2\x98\x85") };
    juce::TextButton favListBtn_ { "Favs" };
    std::array<juce::TextButton, NAMRandomProcessor::kNumLibraries> folderBtn_;   // indexed by Library
    juce::TextButton autoLevelBtn_ { "Auto Level" };
    std::unique_ptr<BAtt> autoLevelAtt_;

    // ----- Status -----
    juce::Label statusLbl_;
    juce::Label namStateLbl_;
    juce::TooltipWindow tooltipWindow_ { this };

    // Panel outlines, filled in resized() and drawn in paint().
    juce::Rectangle<int> ampPanel_, modelPanel_, fxPanel_;

    // Flicker animation after randomize.
    int   flickerFrames_   { 0 };  // counts down from kFlickerTotal
    static constexpr int kFlickerTotal = 18; // ~600 ms @30Hz
    juce::Point<float> pulseCentre_ { 0.0f, 0.0f };

    int  shownRigVersion_ { -1 }, shownRollCount_ { 0 };
    bool dragOver_ { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NAMRandomEditor)
};
