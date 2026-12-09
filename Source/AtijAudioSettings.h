#pragma once
// ATIJ STUDIO standalone apps: the SETTINGS window and saving the audio set-up the moment it changes.
// Master copy: TOOLS/_shared/AtijAudioSettings.h. Each app keeps its own copy next to its sources, so
// every app's repository builds on its own; copy this file over when it changes.
//
// Include it BEFORE juce_audio_plugin_client's detail headers (they #define Component).
#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <functional>

namespace atij {

/** The app's colours and fonts for the SETTINGS window. */
struct SettingsStyle {
    juce::Colour background;   // the window (the app's faceplate)
    juce::Colour glass;        // the NOW RUNNING strip
    juce::Colour glassEdge;
    juce::Colour glassText;
    juce::Colour ok;           // device running
    juce::Colour warn;         // no device / stopped
    juce::Colour hint;         // the footer text
    std::function<juce::Font(float)> caption, value, body;
};

/** JUCE's device selector under a status strip that always shows what is running (driver, device, rate,
    buffer, latency, channels), with a hint for ASIO users. Optionally a "hear the audio input" switch. */
class AudioSettingsPanel : public juce::Component, private juce::ChangeListener, private juce::Timer {
public:
    AudioSettingsPanel(juce::AudioDeviceManager& dm, SettingsStyle s, int maxIns, int maxOuts, bool midiInputs,
                       juce::Value* muteInput = nullptr,
                       const juce::String& inputLabel = "Hear the audio input (use headphones to avoid feedback)",
                       bool midiOutput = false)
        : manager(dm), style(std::move(s)), selector(dm, 0, maxIns, 0, maxOuts, midiInputs, midiOutput, true, false) {
        selector.setItemHeight(28);
        addAndMakeVisible(selector);
        if (muteInput != nullptr) {
            mute.referTo(*muteInput);
            inputToggle.setButtonText(inputLabel);
            inputToggle.setToggleState(!(bool) mute.getValue(), juce::dontSendNotification);
            inputToggle.onClick = [this] { mute.setValue(!inputToggle.getToggleState()); };
            addAndMakeVisible(inputToggle);
        }
        manager.addChangeListener(this);
        refresh();
        startTimerHz(2);
        setSize(620, (midiInputs ? 600 : 540) + (midiOutput ? 40 : 0) + (muteInput != nullptr ? 34 : 0));
    }
    ~AudioSettingsPanel() override { manager.removeChangeListener(this); }

    void paint(juce::Graphics& g) override {
        g.fillAll(style.background);
        auto r = strip.toFloat();
        g.setColour(style.glass);
        g.fillRoundedRectangle(r, 6.f);
        g.setColour(style.glassEdge);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.f, 1.f);
        auto t = r.reduced(14.f, 8.f);
        g.setFont(style.caption(11.f));
        g.setColour(style.glassText.withAlpha(0.6f));
        g.drawText("NOW RUNNING", t.removeFromTop(14.f), juce::Justification::centredLeft);
        g.setFont(style.value(13.f));
        g.setColour(running ? style.ok : style.warn);
        g.drawFittedText(line1, t.removeFromTop(18.f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        g.setColour(style.glassText);
        g.drawFittedText(line2, t.removeFromTop(18.f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);   // long device names
        g.setFont(style.body(12.f));
        g.setColour(style.hint);
        g.drawFittedText(hint, footer, juce::Justification::centredLeft, 2);
    }

    void resized() override {
        auto r = getLocalBounds().reduced(14, 12);
        strip = r.removeFromTop(78);
        r.removeFromTop(8);
        footer = r.removeFromBottom(40);
        if (inputToggle.isVisible()) inputToggle.setBounds(r.removeFromBottom(30));
        selector.setBounds(r);
    }

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override {
        refresh();
        if (inputToggle.isVisible()) inputToggle.setToggleState(!(bool) mute.getValue(), juce::dontSendNotification);
    }

    void refresh() {
        juce::String l1, l2;
        bool ok = false;
        const juce::String dt = juce::String(juce::CharPointer_UTF8("  \xc2\xb7  "));
        if (auto* d = manager.getCurrentAudioDevice()) {
            ok = d->isOpen() && d->isPlaying();
            const double sr = d->getCurrentSampleRate();
            const int bs = d->getCurrentBufferSizeSamples();
            const int ins = d->getActiveInputChannels().countNumberOfSetBits();
            const int outs = d->getActiveOutputChannels().countNumberOfSetBits();
            l1 = d->getTypeName() + dt + d->getName();
            const double rt = sr > 0 ? (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples() + 2.0 * bs) * 1000.0 / sr : 0.0;
            l2 = juce::String(sr / 1000.0, sr == std::floor(sr / 1000.0) * 1000.0 ? 0 : 1) + " kHz" + dt + juce::String(bs) + " samples ("
                 + juce::String(sr > 0 ? bs * 1000.0 / sr : 0.0, 1) + " ms)" + dt + "round trip ~" + juce::String(rt, 1) + " ms" + dt
                 + juce::String(ins) + " in / " + juce::String(outs) + " out";
        } else {
            l1 = "No audio device open";
            l2 = "Choose a driver type and a device below";
        }
        bool hasAsio = false;
        for (auto* t : manager.getAvailableDeviceTypes()) hasAsio |= t->getTypeName() == "ASIO";
        const juce::String h = hasAsio
            ? "For the lowest latency choose ASIO and your interface's driver. With ASIO, set the buffer size in the "
              "driver's own CONTROL PANEL (button above) if it isn't offered here. The app remembers your choice."
            : "Pick the driver type and device, then the sample rate and buffer size (smaller = less latency, more CPU). "
              "The app remembers your choice.";
        if (l1 != line1 || l2 != line2 || ok != running || h != hint) {
            line1 = l1; line2 = l2; running = ok; hint = h;
            repaint();
        }
    }

    juce::AudioDeviceManager& manager;
    SettingsStyle style;
    juce::AudioDeviceSelectorComponent selector;
    juce::ToggleButton inputToggle;
    juce::Value mute;
    juce::Rectangle<int> strip, footer;
    juce::String line1, line2, hint;
    bool running = false;
};

/** Opens the SETTINGS window, or brings the open one to the front. */
inline void showAudioSettings(juce::Component::SafePointer<juce::DialogWindow>& window, juce::AudioDeviceManager& dm,
                              const SettingsStyle& style, juce::Component* centreAround, bool midiInputs,
                              juce::Value* muteInput = nullptr,
                              const juce::String& inputLabel = "Hear the audio input (use headphones to avoid feedback)",
                              bool midiOutput = false, int maxIns = 2, int maxOuts = 2) {
    if (window != nullptr) { window->toFront(true); return; }
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned(new AudioSettingsPanel(dm, style, maxIns, maxOuts, midiInputs, muteInput, inputLabel, midiOutput));
    o.dialogTitle = "Settings";
    o.dialogBackgroundColour = style.background;
    o.useNativeTitleBar = false;
    o.resizable = false;
    o.escapeKeyTriggersCloseButton = true;
    o.componentToCentreAround = centreAround;
    window = o.launchAsync();
    if (window != nullptr) window->setTitleBarHeight(32);
}

/** JUCE's standalone holder saves the audio set-up only on a clean quit, so a crash, a forced close or a
    log-off lost it. This saves it (and the input switch) the moment either changes. */
class DeviceStateSaver : private juce::ChangeListener, private juce::Value::Listener {
public:
    DeviceStateSaver(juce::AudioDeviceManager& dm, juce::Value& muteInput, std::function<void()> saveState)
        : manager(dm), save(std::move(saveState)) {
        mute.referTo(muteInput);
        manager.addChangeListener(this);
        mute.addListener(this);
    }
    ~DeviceStateSaver() override {
        mute.removeListener(this);
        manager.removeChangeListener(this);
    }

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { if (save) save(); }
    void valueChanged(juce::Value&) override { if (save) save(); }

    juce::AudioDeviceManager& manager;
    juce::Value mute;
    std::function<void()> save;
};

}  // namespace atij
