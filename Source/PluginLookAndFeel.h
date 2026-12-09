// =============================================================================
//  PluginLookAndFeel.h — dark accent theme + UI widgets for AtiNAMatiC-Random
// =============================================================================
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// ---- shared colour constants ------------------------------------------------
namespace col {
    inline constexpr juce::uint32 text      = 0xffffffff;
    inline constexpr juce::uint32 textDim   = 0xffc8d2e0;
    inline constexpr juce::uint32 textFaint = 0xff9da8bc;
    inline constexpr juce::uint32 accent    = 0xffb070ff;   // hot purple
    inline constexpr juce::uint32 accentLo  = 0xff7040c0;
    inline constexpr juce::uint32 bg0       = 0xff15121c;
    inline constexpr juce::uint32 bg1       = 0xff0c0a12;
    inline constexpr juce::uint32 header    = 0xff1d1a26;
}

// ---- TitleBadge -------------------------------------------------------------
/** Clickable header badge: shows "AtiNAMatiC · RANDOM".
    Fires onClick when pressed — wire it to toggle the AboutOverlay. */
class TitleBadge : public juce::Component
{
public:
    std::function<void()> onClick;

    TitleBadge() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        // subtle hover tint
        if (isMouseOver())
        {
            g.setColour (juce::Colour (col::accent).withAlpha (0.12f));
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
        }

        auto r = getLocalBounds().reduced (10, 0);
        // "AtiNAMatiC" in dim small text
        g.setFont (juce::Font (juce::FontOptions (10.5f).withStyle ("Bold")));
        g.setColour (juce::Colour (col::textFaint));
        g.drawText ("AtiNAMatiC", r, juce::Justification::centredLeft);

        // "RANDOM" in large accent text to the right
        g.setFont (juce::Font (juce::FontOptions (18.0f).withStyle ("Bold")));
        g.setColour (juce::Colour (col::accent));
        g.drawText ("RANDOM", r, juce::Justification::centred);
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { repaint(); }
    void mouseUp    (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

// ---- AboutOverlay -----------------------------------------------------------
/** Full-screen modal overlay — click anywhere to dismiss. */
class AboutOverlay : public juce::Component
{
public:
    AboutOverlay() { setInterceptsMouseClicks (true, false); }

    void paint (juce::Graphics& g) override
    {
        // fully opaque backdrop — prevents main UI from showing through
        g.setColour (juce::Colour (0xff100c16));
        g.fillAll();

        auto box = getLocalBounds().toFloat().withSizeKeepingCentre (520.0f, 300.0f);
        g.setColour (juce::Colour (col::header));
        g.fillRoundedRectangle (box, 14.0f);
        g.setColour (juce::Colour (col::accent).withAlpha (0.55f));
        g.drawRoundedRectangle (box, 14.0f, 1.5f);

        auto inner = box.reduced (24.0f, 20.0f);

        // Title
        g.setFont (juce::Font (juce::FontOptions (24.0f).withStyle ("Bold")));
        g.setColour (juce::Colour (col::accent));
        auto titleR = inner.removeFromTop (34.0f);
        g.drawText ("AtiNAMatiC-Random", titleR, juce::Justification::centred);

        // Tagline
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.setColour (juce::Colour (col::textDim));
        g.drawText ("Amp + FX Rig Randomizer", inner.removeFromTop (22.0f), juce::Justification::centred);

        inner.removeFromTop (10.0f);

        // Version + company
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.setColour (juce::Colour (col::textFaint));
        g.drawText (juce::String ("v") + JucePlugin_VersionString + juce::String::fromUTF8 ("  \xc2\xb7  \xc2\xa9 2026 ATIJ STUDIO"),
                    inner.removeFromTop (18.0f), juce::Justification::centred);

        inner.removeFromTop (16.0f);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.setColour (juce::Colour (col::textFaint).withAlpha (0.7f));
        for (const char* line : { "Neural Amp Modeler core by Steven Atkinson (MIT)",
                                  "RTNeural by Jatin Chowdhury (BSD-3) \xc2\xb7 GuitarML / AIDA-X model formats",
                                  "Eigen  \xc2\xb7  nlohmann JSON",
                                  "JUCE framework  \xc2\xb7  clap-juce-extensions",
                                  "VST is a trademark of Steinberg Media Technologies GmbH" })
            g.drawText (juce::String::fromUTF8 (line), inner.removeFromTop (16.0f), juce::Justification::centred);

        inner.removeFromTop (10.0f);
        g.setColour (juce::Colour (col::textFaint).withAlpha (0.5f));
        g.drawText ("Click anywhere to close", inner.removeFromTop (14.0f), juce::Justification::centred);
    }

    void mouseUp (const juce::MouseEvent&) override { setVisible (false); }
};


// ---- FxChip -----------------------------------------------------------------
/** One FX pedal in the strip: LED (click = on/off), name + current type
    (click = show its knobs), double-click = re-roll just this pedal. */
class FxChip : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onSelect, onToggle, onReroll;

    FxChip (juce::String name) : name_ (std::move (name)) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void setState (bool on, bool selected, const juce::String& sub)
    {
        if (on == on_ && selected == selected_ && sub == sub_) return;
        on_ = on; selected_ = selected; sub_ = sub;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (juce::Colour (selected_ ? 0xff2a2336 : 0xff1d1a26));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (selected_ ? juce::Colour (col::accent) : juce::Colour (0xff3a3450));
        g.drawRoundedRectangle (r, 6.0f, selected_ ? 1.6f : 1.0f);

        auto led = ledArea().toFloat().withSizeKeepingCentre (10.0f, 10.0f);
        if (on_)
        {
            g.setColour (juce::Colour (0xff55ee88).withAlpha (0.25f));
            g.fillEllipse (led.expanded (4.0f));
        }
        g.setColour (on_ ? juce::Colour (0xff55ee88) : juce::Colour (0xff3a3450));
        g.fillEllipse (led);

        auto text = r.withTrimmedLeft ((float) ledArea().getWidth());
        g.setColour (juce::Colour (on_ ? col::text : col::textFaint));
        g.setFont (juce::Font (juce::FontOptions (12.0f).withStyle ("Bold")));
        g.drawText (name_, text.removeFromTop (text.getHeight() * 0.55f), juce::Justification::bottomLeft);
        g.setColour (juce::Colour (col::textFaint).withAlpha (on_ ? 1.0f : 0.6f));
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText (sub_, text, juce::Justification::topLeft);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! getLocalBounds().contains (e.getPosition())) return;
        if (ledArea().contains (e.getPosition())) { if (onToggle) onToggle(); }
        else if (onSelect) onSelect();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! ledArea().contains (e.getPosition()) && onReroll) onReroll();
    }

private:
    juce::Rectangle<int> ledArea() const { return getLocalBounds().removeFromLeft (26); }

    juce::String name_, sub_;
    bool on_ { false }, selected_ { false };
};

// ============================================================================
class PluginLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PluginLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff121218));
        setColour (juce::Slider::rotarySliderFillColourId,    juce::Colour (0xffb070ff));
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff302a3a));
        setColour (juce::Slider::thumbColourId,               juce::Colour (0xffe4d8ff));
        setColour (juce::Label::textColourId,                 juce::Colour (0xffd6d2e0));
        setColour (juce::TextButton::buttonColourId,          juce::Colour (0xff2a2336));
        setColour (juce::TextButton::textColourOnId,          juce::Colours::white);
        setColour (juce::TextButton::textColourOffId,         juce::Colour (0xffd6d2e0));
        setColour (juce::ComboBox::backgroundColourId,        juce::Colour (0xff1d1a26));
        setColour (juce::ComboBox::outlineColourId,           juce::Colour (0xff3a3450));
        setColour (juce::ComboBox::textColourId,              juce::Colour (0xffe4d8ff));

        // ---- PopupMenu (folder pickers, favourites list) ----
        setColour (juce::PopupMenu::backgroundColourId,            juce::Colour (0xff1d1a26));
        setColour (juce::PopupMenu::textColourId,                  juce::Colour (col::textDim));
        setColour (juce::PopupMenu::headerTextColourId,            juce::Colour (col::accent));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (col::accent).withAlpha (0.28f));
        setColour (juce::PopupMenu::highlightedTextColourId,       juce::Colour (col::text));

        // ---- AlertWindow (Save Favorite dialog) ----
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (col::header));
        setColour (juce::AlertWindow::textColourId,       juce::Colour (col::textDim));
        setColour (juce::AlertWindow::outlineColourId,    juce::Colour (col::accent).withAlpha (0.55f));

        // ---- TextEditor (inside AlertWindow) ----
        setColour (juce::TextEditor::backgroundColourId,      juce::Colour (0xff15121c));
        setColour (juce::TextEditor::textColourId,            juce::Colour (col::text));
        setColour (juce::TextEditor::highlightColourId,       juce::Colour (col::accent).withAlpha (0.35f));
        setColour (juce::TextEditor::outlineColourId,         juce::Colour (0xff3a3450));
        setColour (juce::TextEditor::focusedOutlineColourId,  juce::Colour (col::accent));
        setColour (juce::CaretComponent::caretColourId,       juce::Colour (col::accent));
    }

    // Theme the AlertWindow chrome with a rounded accent border.
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& aw,
                       const juce::Rectangle<int>& textArea,
                       juce::TextLayout& textLayout) override
    {
        auto bounds = aw.getLocalBounds().toFloat();
        g.setColour (juce::Colour (col::header));
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (juce::Colour (col::accent).withAlpha (0.55f));
        g.drawRoundedRectangle (bounds.reduced (0.75f), 10.0f, 1.5f);

        // Title bar accent stripe.
        g.setColour (juce::Colour (col::accent).withAlpha (0.18f));
        g.fillRoundedRectangle (bounds.withHeight (32.0f).reduced (8.0f, 6.0f), 6.0f);

        auto adjusted = textArea.withTrimmedTop (4);
        textLayout.draw (g, adjusted.toFloat());
    }

    /** Big chaos knob: colour shifts from dim purple → bright → reddish as
        the value rises. The owning component sets `chaosTint` on the
        properties bag prior to repaint. */
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle,
                           juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
        auto centre = bounds.getCentre();
        auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float thick = juce::jmax (4.0f, radius * 0.12f);

        // Background ring.
        g.setColour (s.findColour (juce::Slider::rotarySliderOutlineColourId));
        juce::Path bg;
        bg.addCentredArc (centre.x, centre.y, radius - thick * 0.5f, radius - thick * 0.5f,
                           0.0f, startAngle, endAngle, true);
        g.strokePath (bg, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Coloured fill ring with chaos tint.
        const float angle = startAngle + pos * (endAngle - startAngle);
        const auto base = juce::Colour (0xff7050ff);   // dim purple
        const auto warm = juce::Colour (0xffff6060);   // hot red
        auto tint = base.interpolatedWith (warm, juce::jlimit (0.0f, 1.0f, pos));
        g.setColour (tint.withMultipliedAlpha (0.35f + 0.65f * pos));

        juce::Path fg;
        fg.addCentredArc (centre.x, centre.y, radius - thick * 0.5f, radius - thick * 0.5f,
                           0.0f, startAngle, angle, true);
        g.strokePath (fg, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Hub.
        const float hubR = radius * 0.35f;
        g.setColour (juce::Colour (0xff1a1622));
        g.fillEllipse (juce::Rectangle<float> (hubR * 2, hubR * 2).withCentre (centre));
        g.setColour (tint);
        g.drawEllipse (juce::Rectangle<float> (hubR * 2, hubR * 2).withCentre (centre), 1.5f);

        // Pointer.
        juce::Path p;
        p.addRoundedRectangle (-1.5f, -radius * 0.95f, 3.0f, radius * 0.55f, 1.5f);
        p.applyTransform (juce::AffineTransform::rotation (angle).translated (centre));
        g.setColour (juce::Colours::white);
        g.fillPath (p);
    }
};
