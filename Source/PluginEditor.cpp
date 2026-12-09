#include "PluginEditor.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
 #include "RandomSettingsStyle.h"
#endif

namespace
{
    void styleKnob (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 14);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0x44000000));
        s.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffd6d2e0));
    }
    void styleLabel (juce::Label& l, float fontPx = 12.0f, juce::Justification j = juce::Justification::centred)
    {
        l.setJustificationType (j);
        l.setFont (juce::Font (juce::FontOptions (fontPx).withStyle ("Bold")));
        l.setColour (juce::Label::textColourId, juce::Colour (0xffaea3c4));
    }
    // Knob names: larger, brighter and upper case so each knob is found at a glance.
    void styleKnobLabel (juce::Label& l)
    {
        styleLabel (l, 13.0f);
        l.setColour (juce::Label::textColourId, juce::Colour (0xfff0eaff));
    }
    float rawParam (const juce::AudioProcessorValueTreeState& a, const char* id) { return a.getRawParameterValue (id)->load(); }
}

NAMRandomEditor::NAMRandomEditor (NAMRandomProcessor& p)
  : juce::AudioProcessorEditor (&p), proc_ (p)
{
    setLookAndFeel (&laf_);
    // Apply our theme globally so child windows owned by JUCE/the standalone host
    // (Audio/MIDI Settings, file pickers, etc.) also follow the plugin theme.
    juce::LookAndFeel::setDefaultLookAndFeel (&laf_);

    using namespace ParamIDs;

    // Title badge + about overlay
    titleBadge_.onClick = [this]
    {
        const bool show = ! aboutOverlay_.isVisible();
        aboutOverlay_.setVisible (show);
        if (show) aboutOverlay_.toFront (true);
    };
    addAndMakeVisible (titleBadge_);
    addChildComponent (aboutOverlay_);

    // Standalone: audio driver (ASIO on Windows), device, rate, buffer, MIDI footswitch, input switch
    settingsBtn_.setTooltip ("Audio settings: driver, interface, sample rate, buffer size, MIDI footswitch.");
    settingsBtn_.onClick = [this] { openAudioSettings(); };
    if (proc_.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        addAndMakeVisible (settingsBtn_);

    // Rig mode: amp capture + IR loader, or full-rig captures that bring their own cab
    rigAtt_ = std::make_unique<juce::ParameterAttachment> (*proc_.apvts.getParameter (fullRig), [this] (float v)
    {
        fullRigBtn_.setToggleState (v > 0.5f,  juce::dontSendNotification);
        ampCabBtn_ .setToggleState (v <= 0.5f, juce::dontSendNotification);
    });
    ampCabBtn_ .onClick = [this] { rigAtt_->setValueAsCompleteGesture (0.0f); };
    fullRigBtn_.onClick = [this] { rigAtt_->setValueAsCompleteGesture (1.0f); };
    ampCabBtn_ .setTooltip ("Amp + Cab: amp-only captures through the IR loader. Randomize picks an amp and a cab IR.");
    fullRigBtn_.setTooltip ("Full Rig: captures that already include the cab (and any pedals). The IR loader is switched off.");

    // FX master switch, independent of the rig mode
    fxPowerAtt_ = std::make_unique<juce::ParameterAttachment> (*proc_.apvts.getParameter (allFx), [this] (float v)
    {
        fxPowerBtn_.setToggleState (v > 0.5f, juce::dontSendNotification);
        fxPowerBtn_.setButtonText (v > 0.5f ? "ALL FX: ON" : "ALL FX: OFF");
    });
    fxPowerBtn_.onClick = [this] { fxPowerAtt_->setValueAsCompleteGesture (fxPowerBtn_.getToggleState() ? 0.0f : 1.0f); };
    fxPowerBtn_.setTooltip ("Switch every FX pedal on or off at once. While off, Randomize leaves the FX out completely.");
    fxPowerBtn_.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f8a55));
    addAndMakeVisible (fxPowerBtn_);
    fxPowerAtt_->sendInitialUpdate();
    ampCabBtn_ .setConnectedEdges (juce::Button::ConnectedOnRight);
    fullRigBtn_.setConnectedEdges (juce::Button::ConnectedOnLeft);
    for (auto* b : { &ampCabBtn_, &fullRigBtn_ })
    {
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (col::accentLo));
        addAndMakeVisible (*b);
    }
    rigAtt_->sendInitialUpdate();

    // Big chaos
    styleKnob (chaos_);
    addAndMakeVisible (chaos_);
    chaosAtt_ = std::make_unique<SAtt> (proc_.apvts, chaos, chaos_);
    chaos_.setTooltip ("How far each roll strays from the genre's sweet spot.");

    chaosLbl_.setText ("CHAOS", juce::dontSendNotification);
    styleLabel (chaosLbl_, 16.0f);
    chaosLbl_.setColour (juce::Label::textColourId, juce::Colour (0xffe4d8ff));
    addAndMakeVisible (chaosLbl_);

    chaosScaleLbl_.setText (juce::String::fromUTF8 ("Safe  \xe2\x86\x90  \xe2\x80\x94  \xe2\x86\x92  Wild"), juce::dontSendNotification);
    styleLabel (chaosScaleLbl_, 11.0f);
    addAndMakeVisible (chaosScaleLbl_);

    randomizeBtn_.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff4a32a8));
    randomizeBtn_.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff7a52ff));
    randomizeBtn_.onClick = [this] { onRandomize(); };
    randomizeBtn_.setTooltip ("New rig.  Shortcut: Space.  MIDI footswitch: any note, program change or CC press.");
    addAndMakeVisible (randomizeBtn_);

    // Online Random
    onlineBtn_.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f8a55));
    // A plain ParameterAttachment, so only a real click (never a restored
    // session or automation) can open the browser to sign in.
    onlineAtt_ = std::make_unique<juce::ParameterAttachment> (*proc_.apvts.getParameter (online), [this] (float v)
    {
        onlineBtn_.setToggleState (v > 0.5f, juce::dontSendNotification);
    });
    onlineBtn_.onClick = [this]
    {
        const bool turnOn = ! onlineBtn_.getToggleState();
        onlineAtt_->setValueAsCompleteGesture (turnOn ? 1.0f : 0.0f);
        if (turnOn && ! proc_.tone3000().isSignedIn()) signInToTone3000();
    };
    onlineAtt_->sendInitialUpdate();
    onlineBtn_.setTooltip ("Online Random: every roll pulls a random capture (and in AMP + CAB a random cab IR) "
                           "straight from TONE3000, matched to the genre. Needs a free TONE3000 account.");
    t3kBtn_.onClick = [this] { showTone3000Menu(); };
    addAndMakeVisible (onlineBtn_);
    addAndMakeVisible (t3kBtn_);

    // Genre + dice
    genre_.addItemList (GenreProfiles::names(), 1);
    addAndMakeVisible (genre_);
    genreAtt_ = std::make_unique<CAtt> (proc_.apvts, ParamIDs::genre, genre_);
    genreLbl_.setText ("Genre", juce::dontSendNotification);
    styleLabel (genreLbl_, 11.0f, juce::Justification::centredLeft);
    addAndMakeVisible (genreLbl_);

    dice_.addItemList ({ "Balanced", "Aggressive", "Experimental" }, 1);
    addAndMakeVisible (dice_);
    diceAtt_ = std::make_unique<CAtt> (proc_.apvts, ParamIDs::dice, dice_);
    diceLbl_.setText ("Dice", juce::dontSendNotification);
    styleLabel (diceLbl_, 11.0f, juce::Justification::centredLeft);
    addAndMakeVisible (diceLbl_);

    // Locks
    lockLbl_.setText ("Lock", juce::dontSendNotification);
    styleLabel (lockLbl_, 11.0f, juce::Justification::centredLeft);
    addAndMakeVisible (lockLbl_);
    for (auto* b : { &lkGain_, &lkEQ_, &lkCab_, &lkGate_, &lkFx_ })
    {
        b->setColour (juce::ToggleButton::textColourId, juce::Colour (0xffd6d2e0));
        b->setColour (juce::ToggleButton::tickColourId, juce::Colour (col::accent));
        addAndMakeVisible (*b);
    }
    lkGain_.setTooltip ("Keep the amp model(s), gain, tightness and model knobs.");
    lkEQ_  .setTooltip ("Keep Body, Mids and Presence.");
    lkCab_ .setTooltip ("Keep the cab IR and Cab Bright.");
    lkGate_.setTooltip ("Keep the gate threshold.");
    lkFx_  .setTooltip ("Keep every FX pedal as it is.");
    lkGainAtt_ = std::make_unique<BAtt> (proc_.apvts, lockGain, lkGain_);
    lkEQAtt_   = std::make_unique<BAtt> (proc_.apvts, lockEQ,   lkEQ_);
    lkCabAtt_  = std::make_unique<BAtt> (proc_.apvts, lockCab,  lkCab_);
    lkGateAtt_ = std::make_unique<BAtt> (proc_.apvts, lockGate, lkGate_);
    lkFxAtt_   = std::make_unique<BAtt> (proc_.apvts, lockFx,   lkFx_);

    // Amp tone knobs
    setupKnob (tone_[0], "Tight",      tightness, "Pre-amp low cut. Higher = tighter low end.");
    setupKnob (tone_[1], "Body",       body,      "Low shelf after the amp.");
    setupKnob (tone_[2], "Mids",       mids,      "Mid bell after the amp.");
    setupKnob (tone_[3], "Presence",   presence,  "High shelf after the amp.");
    setupKnob (tone_[4], "Cab Bright", cabBright, "High shelf after the cab: air or less fizz.");
    setupKnob (tone_[5], "Gain",       gain,      "Input level into the amp.");
    setupKnob (tone_[6], "Gate",       gateThr,   "Noise gate threshold.");
    setupKnob (tone_[7], "A / B Mix",  ampMix,    "Blend toward the second amp (only when a roll picked two).");
    setupKnob (tone_[8], "Mix",        mix,       "Parallel blend with the dry DI.");

    // Model knobs (conditioned GuitarML / AIDA-X models only)
    for (int k = 0; k < kNumModelKnobs; ++k)
        setupKnob (model_[(size_t) k], "Knob " + juce::String (k + 1), modelKnob[(size_t) k],
                   "A knob of the loaded model itself (conditioned GuitarML or AIDA-X captures).");
    styleLabel (modelLbl_, 11.0f, juce::Justification::centredLeft);
    addAndMakeVisible (modelLbl_);

    // FX strip
    fxLbl_.setText (juce::String::fromUTF8 ("LED = pedal on/off  \xc2\xb7  click = edit  \xc2\xb7  double-click = re-roll pedal"), juce::dontSendNotification);
    styleLabel (fxLbl_, 11.0f, juce::Justification::centredLeft);
    addAndMakeVisible (fxLbl_);
    for (int b = 0; b < FxBlocks::Count; ++b)
    {
        const auto& desc = FxBlocks::all()[(size_t) b];
        auto chip = std::make_unique<FxChip> (desc.name);
        chip->setTooltip (juce::String (desc.name) + ": click the LED to switch on/off, click the name to edit, double-click to re-roll.");
        chipAtts_[(size_t) b] = std::make_unique<juce::ParameterAttachment> (*proc_.apvts.getParameter (desc.onId), [] (float) {});
        chip->onToggle = [this, b, &desc]
        {
            chipAtts_[(size_t) b]->setValueAsCompleteGesture (rawParam (proc_.apvts, desc.onId) > 0.5f ? 0.0f : 1.0f);
        };
        chip->onSelect = [this, b] { selectFx (b); };
        chip->onReroll = [this, b] { selectFx (b); proc_.rerollFx (b); };
        addAndMakeVisible (*chip);
        chips_[(size_t) b] = std::move (chip);
    }
    addAndMakeVisible (fxType_);
    for (auto& k : fxKnob_)
    {
        styleKnob (k.slider);
        styleKnobLabel (k.label);
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
    }
    selectFx (0);

    // Toolbar
    undoBtn_.onClick     = [this] { proc_.undo(); };
    redoBtn_.onClick     = [this] { proc_.redo(); };
    favBtn_.onClick      = [this] { onSaveFavorite(); };
    favListBtn_.onClick  = [this] { showFavoritesMenu(); };
    {
        const char* names[] { "Amp Folder", "Rig Folder", "IR Folder", "Space Folder" };
        const char* tips[]  { "AMP + CAB captures (amp only, no cab): .nam (incl. A2), GuitarML .json, AIDA-X .json / .aidax.",
                              "FULL RIG captures (cab, and maybe pedals, baked in): .nam (incl. A2), GuitarML .json, AIDA-X .json / .aidax.",
                              "Cab IRs for AMP + CAB mode: .wav / .aif / .aiff / .flac.",
                              "Space (reverb) IRs for the reverb's Space IR type: rooms, halls, plates, ambiences. .wav / .aif / .aiff / .flac." };
        for (int l = 0; l < NAMRandomProcessor::kNumLibraries; ++l)
        {
            auto& b = folderBtn_[(size_t) l];
            b.setButtonText (juce::String (names[l]) + juce::String::fromUTF8 ("\xe2\x80\xa6"));
            b.setTooltip (juce::String (tips[l]) + " Or drop a folder / file on the plugin.");
            b.onClick = [this, l] { showFolderMenu ((Library) l); };
            addAndMakeVisible (b);
        }
    }
    undoBtn_.setTooltip ("Undo (Ctrl+Z)");
    redoBtn_.setTooltip ("Redo (Ctrl+Y)");
    favBtn_ .setTooltip ("Save this sound as a favourite (Ctrl+S)");
    autoLevelBtn_.setClickingTogglesState (true);
    autoLevelBtn_.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff2f8a55));
    autoLevelAtt_ = std::make_unique<BAtt> (proc_.apvts, autoLevel, autoLevelBtn_);
    for (auto* b : { &undoBtn_, &redoBtn_, &favBtn_, &favListBtn_, &autoLevelBtn_ })
        addAndMakeVisible (*b);

    styleLabel (statusLbl_, 11.0f, juce::Justification::centredLeft);
    statusLbl_.setColour (juce::Label::textColourId, juce::Colour (0xff8a82a0));
    addAndMakeVisible (statusLbl_);

    namStateLbl_.setFont (juce::Font (juce::FontOptions (11.0f).withStyle ("Bold")));
    namStateLbl_.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (namStateLbl_);

    // Keyboard shortcuts belong to the editor: buttons must not grab focus,
    // or Space would "click" whichever button was pressed last.
    for (auto* c : getChildren())
        if (auto* b = dynamic_cast<juce::Button*> (c)) b->setWantsKeyboardFocus (false);
    setWantsKeyboardFocus (true);

    shownRollCount_ = proc_.rollCount();
    setSize (820, 700);   // last: triggers resized(), which needs every child created
    startTimerHz (30);
    timerCallback();
}

void NAMRandomEditor::openAudioSettings()
{
   #if JucePlugin_Build_Standalone
    if (auto* h = juce::StandalonePluginHolder::getInstance())
    {
        atij::showAudioSettings (settingsWindow_, h->deviceManager, randomSettingsStyle(), this, true,
                                 &h->getMuteInputValue(), randomInputSwitchLabel());
    }
   #endif
}

NAMRandomEditor::~NAMRandomEditor()
{
    if (settingsWindow_ != nullptr)
        delete settingsWindow_.getComponent();   // it shows the standalone's audio device, which goes with the app
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void NAMRandomEditor::setupKnob (Knob& k, const juce::String& label, const char* paramId, const juce::String& tooltip)
{
    styleKnob (k.slider);
    k.slider.setTooltip (tooltip);
    addAndMakeVisible (k.slider);
    k.att = std::make_unique<SAtt> (proc_.apvts, paramId, k.slider);
    k.label.setText (label.toUpperCase(), juce::dontSendNotification);
    styleKnobLabel (k.label);
    addAndMakeVisible (k.label);
}

void NAMRandomEditor::selectFx (int block)
{
    selectedFx_ = block;
    const auto& desc = FxBlocks::all()[(size_t) block];

    fxTypeAtt_.reset();
    fxType_.clear (juce::dontSendNotification);
    fxType_.setVisible (desc.typeId != nullptr);
    if (desc.typeId != nullptr)
    {
        fxType_.addItemList (desc.types(), 1);
        fxTypeAtt_ = std::make_unique<CAtt> (proc_.apvts, desc.typeId, fxType_);
    }

    for (int k = 0; k < (int) fxKnob_.size(); ++k)
    {
        auto& knob = fxKnob_[(size_t) k];
        knob.att.reset();
        const bool used = k < desc.numKnobs();
        knob.slider.setVisible (used);
        knob.label.setVisible (used);
        if (used)
        {
            knob.label.setText (juce::String (desc.knobNames[(size_t) k]).toUpperCase(), juce::dontSendNotification);
            knob.att = std::make_unique<SAtt> (proc_.apvts, desc.knobIds[(size_t) k], knob.slider);
        }
    }
    resized();
}

void NAMRandomEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient grad (juce::Colour (col::bg0), 0.0f, 0.0f,
                               juce::Colour (col::bg1), 0.0f, (float) getHeight(), false);
    g.setGradientFill (grad);
    g.fillAll();

    auto header = getLocalBounds().removeFromTop (38).toFloat();
    g.setColour (juce::Colour (col::header));
    g.fillRect (header);

    // Tagline to the right of the title badge.
    g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
    g.setColour (juce::Colour (col::textDim));
    g.drawText ("Amp + FX Rig Randomizer", header.withTrimmedLeft (250.0f), juce::Justification::centredLeft);

    for (const auto& panel : { ampPanel_, modelPanel_, fxPanel_ })
    {
        g.setColour (juce::Colour (0x40000000));
        g.fillRoundedRectangle (panel.toFloat(), 8.0f);
        g.setColour (juce::Colour (0xff2a2336));
        g.drawRoundedRectangle (panel.toFloat(), 8.0f, 1.0f);
    }
}

void NAMRandomEditor::paintOverChildren (juce::Graphics& g)
{
    // Flicker overlay after randomize: brief tinted flash + expanding pulse rings.
    if (flickerFrames_ > 0)
    {
        const float t  = (float) flickerFrames_ / (float) kFlickerTotal; // 1 → 0
        const float ti = 1.0f - t;

        g.setColour (juce::Colour (col::accent).withAlpha (std::pow (t, 2.0f) * 0.18f));
        g.fillAll();

        const float maxR = (float) juce::jmax (getWidth(), getHeight()) * 0.65f;
        const float r    = maxR * ti;
        g.setColour (juce::Colour (0xffe4d8ff).withAlpha (std::pow (t, 1.5f) * 0.55f));
        g.drawEllipse (pulseCentre_.x - r, pulseCentre_.y - r, r * 2.0f, r * 2.0f, juce::jmax (1.0f, 3.0f * t));

        const float r2 = maxR * 0.55f * ti;
        g.setColour (juce::Colour (col::accent).withAlpha (std::pow (t, 1.2f) * 0.45f));
        g.drawEllipse (pulseCentre_.x - r2, pulseCentre_.y - r2, r2 * 2.0f, r2 * 2.0f, juce::jmax (1.0f, 2.0f * t));
    }

    if (dragOver_)
    {
        g.setColour (juce::Colour (col::accent).withAlpha (0.12f));
        g.fillAll();
        g.setColour (juce::Colour (col::accent));
        g.drawRect (getLocalBounds(), 3);
        g.setFont (juce::Font (juce::FontOptions (16.0f).withStyle ("Bold")));
        g.drawText ("Drop an amp model, an IR, or a folder of either", getLocalBounds(), juce::Justification::centred);
    }
}

void NAMRandomEditor::resized()
{
    auto r = getLocalBounds();
    aboutOverlay_.setBounds (r);

    auto header = r.removeFromTop (38);
    titleBadge_.setBounds (header.removeFromLeft (240));
    auto rig = header.removeFromRight (200).reduced (8, 6);
    if (settingsBtn_.isVisible())
        settingsBtn_.setBounds (header.removeFromRight (96).reduced (4, 6));
    ampCabBtn_ .setBounds (rig.removeFromLeft (rig.getWidth() / 2));
    fullRigBtn_.setBounds (rig);

    auto bottomBar = r.removeFromBottom (28);
    namStateLbl_.setBounds (bottomBar.removeFromRight (150).reduced (6, 4));
    statusLbl_.setBounds (bottomBar.reduced (8, 4));

    auto tools = r.removeFromTop (32).reduced (8, 4);
    auto place = [&tools] (juce::Component& c, int w, int gapAfter) { c.setBounds (tools.removeFromLeft (w)); tools.removeFromLeft (gapAfter); };
    place (folderBtn_[0], 98, 4);
    place (folderBtn_[1], 92, 4);
    place (folderBtn_[2], 84, 4);
    place (folderBtn_[3], 106, 12);
    place (undoBtn_, 60, 4);
    place (redoBtn_, 60, 12);
    place (favBtn_, 80, 4);
    place (favListBtn_, 60, 12);
    place (autoLevelBtn_, 100, 0);

    // ----- Left: chaos + randomize + genre / dice + locks -----
    auto left = r.removeFromLeft (250).reduced (12, 6);
    chaosLbl_.setBounds (left.removeFromTop (22));
    chaos_.setBounds (left.removeFromTop (170).reduced (10));
    chaosScaleLbl_.setBounds (left.removeFromTop (16));
    left.removeFromTop (6);
    randomizeBtn_.setBounds (left.removeFromTop (44).reduced (8, 0));
    left.removeFromTop (6);
    {
        auto row = left.removeFromTop (26).reduced (8, 0);
        onlineBtn_.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
        t3kBtn_.setBounds (row.withTrimmedLeft (4));
    }
    left.removeFromTop (10);

    auto gRow = left.removeFromTop (44);
    {
        auto a = gRow.removeFromLeft (gRow.getWidth() / 2).reduced (4);
        genreLbl_.setBounds (a.removeFromTop (14));
        genre_.setBounds (a);
    }
    {
        auto a = gRow.reduced (4);
        diceLbl_.setBounds (a.removeFromTop (14));
        dice_.setBounds (a);
    }

    left.removeFromTop (8);
    lockLbl_.setBounds (left.removeFromTop (16));
    auto lockRow1 = left.removeFromTop (26);
    auto lockRow2 = left.removeFromTop (26);
    const int lw = lockRow1.getWidth() / 3;
    lkGain_.setBounds (lockRow1.removeFromLeft (lw));
    lkEQ_  .setBounds (lockRow1.removeFromLeft (lw));
    lkCab_ .setBounds (lockRow1);
    lkGate_.setBounds (lockRow2.removeFromLeft (lw));
    lkFx_  .setBounds (lockRow2.removeFromLeft (lw));

    // ----- Right: amp tone grid, model knobs, FX strip -----
    auto right = r.reduced (8, 6);
    auto layoutKnob = [] (Knob& k, juce::Rectangle<int> cell)
    {
        cell.removeFromBottom (6);    // keep each value box clear of the next row's name
        k.label.setBounds (cell.removeFromTop (18));
        k.slider.setBounds (cell);
    };

    ampPanel_ = right.removeFromTop (256);
    {
        auto grid = ampPanel_.reduced (6, 8);
        const int cw = grid.getWidth() / 5, rh = grid.getHeight() / 2;
        for (int i = 0; i < (int) tone_.size(); ++i)
            layoutKnob (tone_[(size_t) i], { grid.getX() + (i % 5) * cw, grid.getY() + (i / 5) * rh, cw, rh });
    }

    right.removeFromTop (6);
    modelPanel_ = right.removeFromTop (100);
    {
        auto m = modelPanel_.reduced (8, 4);
        modelLbl_.setBounds (m.removeFromLeft (150));
        const int cw = m.getWidth() / ParamIDs::kNumModelKnobs;
        for (auto& k : model_) layoutKnob (k, m.removeFromLeft (cw).reduced (2, 0));
    }

    right.removeFromTop (6);
    fxPanel_ = right;
    {
        auto f = fxPanel_.reduced (8, 4);
        auto fxHeader = f.removeFromTop (26);
        fxPowerBtn_.setBounds (fxHeader.removeFromLeft (110).reduced (0, 2));
        fxLbl_.setBounds (fxHeader.withTrimmedLeft (10));
        auto chipsRow = f.removeFromTop (40);
        const int cw = chipsRow.getWidth() / FxBlocks::Count;
        for (auto& c : chips_) c->setBounds (chipsRow.removeFromLeft (cw).reduced (2, 2));
        f.removeFromTop (4);
        auto typeArea = f.removeFromLeft (130);
        fxType_.setBounds (typeArea.withSizeKeepingCentre (120, 26));
        const int kw = f.getWidth() / (int) fxKnob_.size();
        for (auto& k : fxKnob_) layoutKnob (k, f.removeFromLeft (kw).reduced (2, 0));
    }
}

void NAMRandomEditor::timerCallback()
{
    if (flickerFrames_ > 0) { --flickerFrames_; repaint(); }
    if (shownRollCount_ != proc_.rollCount())       // button, shortcut or MIDI footswitch
    {
        shownRollCount_ = proc_.rollCount();
        flickerFrames_ = kFlickerTotal;
        pulseCentre_   = randomizeBtn_.getBounds().toFloat().getCentre();
    }
    autoLevelBtn_.setTooltip ("Auto Level: every new rig plays at the same volume (measured from the first second you play). "
                              "Current correction: " + juce::String (proc_.autoLevelDb(), 1) + " dB");

    const auto& a = proc_.apvts;
    const bool fxOn = rawParam (a, ParamIDs::allFx) > 0.5f;
    const bool cabOn = rawParam (a, ParamIDs::fullRig) < 0.5f;
    for (int b = 0; b < FxBlocks::Count; ++b)
    {
        const auto& desc = FxBlocks::all()[(size_t) b];
        juce::String sub;
        if (b == FxBlocks::Reverb && rawParam (a, ParamIDs::revType) > 0.5f && proc_.currentSpacePath.isNotEmpty())
            sub = juce::File (proc_.currentSpacePath).getFileNameWithoutExtension().upToLastOccurrenceOf (" [", false, false);
        else if (desc.typeId != nullptr)          sub = desc.typeNames[(size_t) juce::jlimit (0, desc.numTypes() - 1, (int) rawParam (a, desc.typeId))];
        else if (b == FxBlocks::Reverb)           sub = ReverbPedal::sizeName (rawParam (a, ParamIDs::revSize));
        else if (auto* p = a.getParameter (ParamIDs::eqMidGain)) sub = "Mid " + p->getCurrentValueAsText();
        chips_[(size_t) b]->setState (rawParam (a, desc.onId) > 0.5f, b == selectedFx_, sub);
    }
    const float fxAlpha = fxOn ? 1.0f : 0.4f;
    for (auto& c : chips_) c->setAlpha (fxAlpha);
    for (auto& k : fxKnob_) { k.slider.setAlpha (fxAlpha); k.label.setAlpha (fxAlpha); }
    fxType_.setAlpha (fxAlpha);
    lkFx_.setEnabled (fxOn);
    // Full Rig: the IR loader is off, so its controls are greyed out.
    // The folders the current mode doesn't use are greyed out too.
    for (auto* c : std::initializer_list<juce::Component*> { &tone_[4].slider, &tone_[4].label,
                                                             &folderBtn_[(size_t) Library::Amps], &folderBtn_[(size_t) Library::IRs] })
        c->setAlpha (cabOn ? 1.0f : 0.4f);
    folderBtn_[(size_t) Library::Rigs].setAlpha (cabOn ? 0.4f : 1.0f);
    lkCab_.setEnabled (cabOn);

    undoBtn_.setEnabled (proc_.history().canUndo());
    redoBtn_.setEnabled (proc_.history().canRedo());

    if (shownRigVersion_ != proc_.rigVersion())
    {
        shownRigVersion_ = proc_.rigVersion();
        refreshModelKnobs();
        saveStandaloneState();
    }
    refreshStatus();
}

void NAMRandomEditor::saveStandaloneState()
{
    // The standalone wrapper only writes its settings on a clean exit; save the
    // rig as soon as it changes instead, so a crash, a force-quit or a Windows
    // shutdown never loses it. (The audio device: StandaloneApp's DeviceStateSaver.)
   #if JucePlugin_Build_Standalone
    if (proc_.wrapperType != juce::AudioProcessor::wrapperType_Standalone) return;
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        holder->savePluginState();
        if (auto* file = dynamic_cast<juce::PropertiesFile*> (holder->settings.get()))
            file->saveIfNeeded();
    }
   #endif
}

bool NAMRandomEditor::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress::spaceKey)                    { onRandomize();   return true; }
    if (k == juce::KeyPress ('z', cmd, 0))                { proc_.undo();    return true; }
    if (k == juce::KeyPress ('y', cmd, 0)
        || k == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0)) { proc_.redo(); return true; }
    if (k == juce::KeyPress ('s', cmd, 0))                { onSaveFavorite(); return true; }
    return false;
}

void NAMRandomEditor::refreshModelKnobs()
{
    const auto params = proc_.ampA().getParams();
    const auto format = proc_.ampA().getFormat();
    for (int k = 0; k < (int) model_.size(); ++k)
    {
        auto& knob = model_[(size_t) k];
        const bool used = k < (int) params.size();
        knob.slider.setVisible (used);
        knob.label.setVisible (used);
        if (used) knob.label.setText (params[(size_t) k].name.toUpperCase(), juce::dontSendNotification);
    }

    juce::String text;
    if (format == AmpModel::Format::None) text = "MODEL\nno amp loaded";
    else
    {
        text << "MODEL\n" << AmpModel::formatName (format);
        if (params.empty()) text << "\n(no model knobs)";
    }
    modelLbl_.setText (text, juce::dontSendNotification);
}

void NAMRandomEditor::refreshStatus()
{
    auto name = [] (const juce::String& path)
    {
        return juce::File (path).getFileNameWithoutExtension()
                   .upToLastOccurrenceOf (" [", false, false);   // TONE3000 cache files end in [tone-model]
    };

    auto& t3k = proc_.tone3000();
    t3kBtn_.setButtonText (t3k.isSignedIn() ? (t3k.username().isNotEmpty() ? t3k.username() : juce::String ("TONE3000"))
                                            : juce::String ("Sign in"));
    juce::String s;
    if (rawParam (proc_.apvts, ParamIDs::online) > 0.5f)
    {
        if (t3k.isSigningIn())        s << juce::String::fromUTF8 ("Finish signing in to TONE3000 in your browser\xe2\x80\xa6");
        else if (! t3k.isSignedIn())  s << (onlineMsg_.isNotEmpty() ? onlineMsg_ : juce::String ("Online: click Sign in to connect TONE3000"));
        else if (const auto os = proc_.onlineStatus(); os.isNotEmpty()) s << os;
        else                          s << (onlineMsg_.isNotEmpty() ? onlineMsg_ : juce::String ("Online: ready, press Randomize"));
    }
    else if (proc_.isScanning()) s << juce::String::fromUTF8 ("Scanning libraries\xe2\x80\xa6");
    else if (proc_.captureLibrary() == Library::Rigs)
        s << proc_.bank (Library::Rigs).size() << " full-rig captures";
    else
        s << proc_.bank (Library::Amps).size() << juce::String::fromUTF8 (" amp captures  \xc2\xb7  ") << proc_.bank (Library::IRs).size() << " IRs";
    if (const int left = proc_.bank (Library::Amps).pendingAnalysis() + proc_.bank (Library::Rigs).pendingAnalysis(); left > 0)
        s << juce::String::fromUTF8 ("  \xc2\xb7  measuring amp gain\xe2\x80\xa6 ") << left << " left";
    if (proc_.currentAmpAPath.isNotEmpty()) s << juce::String::fromUTF8 ("  \xc2\xb7  Amp: ") << name (proc_.currentAmpAPath);
    if (proc_.currentAmpBPath.isNotEmpty()) s << " + " << name (proc_.currentAmpBPath);
    if (proc_.currentCabPath.isNotEmpty() && proc_.captureLibrary() == Library::Amps) s << juce::String::fromUTF8 ("  \xc2\xb7  Cab: ") << name (proc_.currentCabPath);

    const auto error = proc_.modelFault() ? juce::String ("The amp model produced invalid output and was muted.")
                                          : proc_.lastLoadError;
    const bool failed = error.isNotEmpty();
    statusLbl_.setText (failed ? error : s, juce::dontSendNotification);
    statusLbl_.setTooltip (s);

    juce::String state;
    juce::Colour colour;
    if (proc_.isFetchingOnline())      { state = juce::String::fromUTF8 ("\xe2\x97\x8c ONLINE");   colour = juce::Colour (0xff66ccff); }
    else if (proc_.isBusy())           { state = juce::String::fromUTF8 ("\xe2\x97\x8c LOADING");  colour = juce::Colour (0xffffcc55); }
    else if (failed)                   { state = juce::String::fromUTF8 ("\xe2\x97\x8f LOAD FAIL"); colour = juce::Colour (0xffff5555); }
    else if (proc_.ampA().isLoaded())  { state = juce::String::fromUTF8 ("\xe2\x97\x8f AMP: ON");   colour = juce::Colour (0xff55ee88); }
    else                               { state = juce::String::fromUTF8 ("\xe2\x97\x8b AMP: OFF");  colour = juce::Colour (0xff6a6280); }
    namStateLbl_.setText (state, juce::dontSendNotification);
    namStateLbl_.setColour (juce::Label::textColourId, colour);
    namStateLbl_.setTooltip (failed ? error : juce::String());
}

void NAMRandomEditor::signInToTone3000()
{
    onlineMsg_.clear();
    proc_.tone3000().signIn ([safe = juce::Component::SafePointer<NAMRandomEditor> (this)] (bool ok, juce::String message)
    {
        if (safe == nullptr) return;
        auto& t3k = safe->proc_.tone3000();
        safe->onlineMsg_ = ok ? "Signed in to TONE3000" + (t3k.username().isNotEmpty() ? " as " + t3k.username() : juce::String())
                              : "TONE3000 sign-in failed: " + message;
    });
}

void NAMRandomEditor::showTone3000Menu()
{
    auto& t3k = proc_.tone3000();
    juce::PopupMenu m;
    if (t3k.isSignedIn())
    {
        m.addSectionHeader ("TONE3000: " + (t3k.username().isNotEmpty() ? t3k.username() : juce::String ("signed in")));
        m.addItem (2, "Open downloaded captures folder");
        m.addItem (3, "Sign out");
    }
    else
    {
        m.addItem (1, juce::String::fromUTF8 ("Sign in to TONE3000\xe2\x80\xa6"));
        m.addItem (2, "Open downloaded captures folder", OnlineRoller::cacheDir().isDirectory());
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (t3kBtn_), [this] (int r)
    {
        if (r == 1) signInToTone3000();
        else if (r == 2) OnlineRoller::cacheDir().startAsProcess();
        else if (r == 3) { proc_.tone3000().signOut(); onlineMsg_ = "Signed out of TONE3000"; }
    });
}

void NAMRandomEditor::onRandomize()
{
    proc_.randomize();   // the timer sees rollCount() change and flashes
}

void NAMRandomEditor::onSaveFavorite()
{
    auto* aw = new juce::AlertWindow ("Save Favorite", "Name this preset:", juce::MessageBoxIconType::NoIcon);
    aw->setLookAndFeel (&laf_);
    aw->addTextEditor ("name", "Random " + juce::Time::getCurrentTime().formatted ("%H:%M:%S"));
    aw->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    // Centre dialog over the plugin window rather than the user's screen centre.
    aw->centreAroundComponent (this, 360, 210);
    aw->enterModalState (true,
        juce::ModalCallbackFunction::create ([this, aw] (int result)
        {
            std::unique_ptr<juce::AlertWindow> own (aw);
            if (result == 1)
                proc_.favorites().add (aw->getTextEditorContents ("name"), proc_.captureSnapshot());
        }), false);
}

void NAMRandomEditor::showFavoritesMenu()
{
    auto& fav = proc_.favorites();
    fav.reload();
    juce::PopupMenu m, del;
    if (fav.size() == 0)
        m.addItem (1, "(no favorites yet)", false);
    for (int i = 0; i < fav.size(); ++i)
    {
        m.addItem (i + 1, fav.nameAt (i));
        del.addItem (10000 + i, fav.nameAt (i));
    }
    if (fav.size() > 0)
    {
        m.addSeparator();
        m.addSubMenu ("Delete", del);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (favListBtn_),
        [this] (int r)
        {
            auto& f = proc_.favorites();
            if (r >= 10000)  { if (r - 10000 < f.size()) f.removeAt (r - 10000); }
            else if (r > 0)  { if (r - 1 < f.size()) proc_.restoreSnapshot (f.stateAt (r - 1), true); }
        });
}

void NAMRandomEditor::chooseFolder (Library l)
{
    const char* titles[] { "Pick the AMP + CAB captures folder", "Pick the FULL RIG captures folder", "Pick the cab IR folder", "Pick the space (reverb) IR folder" };
    auto chooser = std::make_shared<juce::FileChooser> (titles[(int) l], proc_.libraryDir (l), juce::String());
    chooser->launchAsync (juce::FileBrowserComponent::canSelectDirectories,
        [this, chooser, l] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.isDirectory()) proc_.setLibraryDir (l, f);
        });
}

void NAMRandomEditor::showFolderMenu (Library l)
{
    const char* unset[] { "(no amp captures folder set)", "(no full-rig captures folder set)", "(no IR folder set)", "(no space IR folder set)" };
    const auto cur = proc_.libraryDir (l);
    juce::PopupMenu m;
    m.addSectionHeader (cur.isDirectory() ? cur.getFullPathName() : unset[(int) l]);
    m.addItem (1, juce::String::fromUTF8 ("Choose folder\xe2\x80\xa6"));
    m.addItem (2, "Rescan", cur.isDirectory());
    m.addItem (3, "Clear folder", cur.isDirectory());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (folderBtn_[(size_t) l]),
        [this, l, cur] (int r)
        {
            if (r == 1)      chooseFolder (l);
            else if (r == 2) proc_.setLibraryDir (l, cur);
            else if (r == 3) proc_.clearLibrary (l);
        });
}

void NAMRandomEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver_ = false;
    repaint();

    auto containsAny = [] (const juce::File& dir, const char* pattern, auto accept)
    {
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, pattern, juce::File::findFiles))
            if (accept (e.getFile())) return true;
        return false;
    };

    for (const auto& path : files)
    {
        const juce::File f (path);
        if (f.isDirectory())
        {
            if (containsAny (f, "*.nam;*.json;*.aidax", [] (const juce::File& x) { return AmpModel::isModelFile (x); }))
                proc_.setLibraryDir (proc_.captureLibrary(), f);   // captures folder of the current rig mode
            else if (containsAny (f, "*.wav;*.aif;*.aiff;*.flac", [] (const juce::File&) { return true; }))
                proc_.setLibraryDir (Library::IRs, f);
        }
        else if (AmpModel::isModelFile (f)) proc_.loadAmpFile (f);
        else if (ModelBank::isIrFile (f))   proc_.loadCabFile (f);
    }
}
