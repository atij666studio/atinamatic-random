// The standalone app's own window, replacing JUCE's stock one: its title-bar "Options" button and
// "input is muted" strip are now the SETTINGS button in the header. The SETTINGS window is shared with the
// other ATIJ STUDIO apps: driver (ASIO on Windows), device, rate, buffer, MIDI footswitch, and the input switch.
// The audio set-up is saved the moment it changes.
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

#include "AtijAudioSettings.h"
#include "PluginLookAndFeel.h"

#if JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP

namespace
{
    class RandomStandaloneWindow : public juce::DocumentWindow
    {
    public:
        explicit RandomStandaloneWindow (juce::PropertySet* settings)
            : juce::DocumentWindow ("AtiNAMatiC-Random", juce::Colour (col::header),
                                    juce::DocumentWindow::minimiseButton | juce::DocumentWindow::closeButton)
        {
            juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
            setLookAndFeel (&lookAndFeel);

            holder = std::make_unique<juce::StandalonePluginHolder> (settings, false);
            auto* h = holder.get();
            // An amp is played through: the guitar input is heard, unlike JUCE's "muted to avoid feedback"
            // default. Applied once (earlier versions saved that default); after this the SETTINGS switch is kept.
            if (settings != nullptr && ! settings->getBoolValue ("inputDefaultApplied", false))
            {
                h->getMuteInputValue().setValue (false);
                settings->setValue ("inputDefaultApplied", true);
            }
            saver = std::make_unique<atij::DeviceStateSaver> (h->deviceManager, h->getMuteInputValue(), [h]
            {
                h->saveAudioDeviceState();   // remembered at once, not only on a clean quit
                if (auto* f = dynamic_cast<juce::PropertiesFile*> (h->settings.get()))
                    f->saveIfNeeded();
            });

            setUsingNativeTitleBar (false);
            setTitleBarHeight (30);
            setResizable (false, false);
            if (auto* editor = h->processor->createEditorIfNeeded())
            {
                const int w = editor->getWidth(), hgt = editor->getHeight();
                setContentOwned (editor, true);
                setContentComponentSize (w, hgt);
            }

            auto* props = h->settings.get();
            const int x = props != nullptr ? props->getIntValue ("windowX", -10000) : -10000;
            const int y = props != nullptr ? props->getIntValue ("windowY", -10000) : -10000;
            const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForPoint ({ x + 50, y + 20 });
            if (x > -10000 && y > -10000 && display != nullptr && display->userArea.contains (x + 50, y + 20))
                setTopLeftPosition (x, y);
            else
                centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        ~RandomStandaloneWindow() override
        {
            if (auto* props = holder->settings.get())
            {
                props->setValue ("windowX", getX());
                props->setValue ("windowY", getY());
            }
            saver = nullptr;
            clearContentComponent();   // the editor goes before the processor
            holder = nullptr;          // saves the plug-in's state and closes the audio device
            setLookAndFeel (nullptr);
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

    private:
        PluginLookAndFeel lookAndFeel;   // declared first: destroyed last
        std::unique_ptr<juce::StandalonePluginHolder> holder;
        std::unique_ptr<atij::DeviceStateSaver> saver;
    };

    class RandomStandaloneApp : public juce::JUCEApplication
    {
    public:
        RandomStandaloneApp()
        {
            // the same settings file as JUCE's stock standalone used: earlier versions' audio set-up carries over
            juce::PropertiesFile::Options options;
            options.applicationName = juce::CharPointer_UTF8 (JucePlugin_Name);
            options.filenameSuffix = ".settings";
            options.osxLibrarySubFolder = "Application Support";
           #if JUCE_LINUX || JUCE_BSD
            options.folderName = "~/.config";
           #else
            options.folderName = "";
           #endif
            appProperties.setStorageParameters (options);
        }

        const juce::String getApplicationName() override        { return juce::CharPointer_UTF8 (JucePlugin_Name); }
        const juce::String getApplicationVersion() override     { return JucePlugin_VersionString; }
        bool moreThanOneInstanceAllowed() override              { return true; }
        void anotherInstanceStarted (const juce::String&) override {}

        void initialise (const juce::String&) override
        {
            window = std::make_unique<RandomStandaloneWindow> (appProperties.getUserSettings());
        }

        void shutdown() override
        {
            window = nullptr;
            appProperties.saveIfNeeded();
        }

        void systemRequestedQuit() override
        {
            if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
                juce::Timer::callAfterDelay (100, []
                {
                    if (auto* app = juce::JUCEApplicationBase::getInstance())
                        app->systemRequestedQuit();
                });
            else
                quit();
        }

    private:
        juce::ApplicationProperties appProperties;
        std::unique_ptr<RandomStandaloneWindow> window;
    };
}

juce::JUCEApplicationBase* juce_CreateApplication();
juce::JUCEApplicationBase* juce_CreateApplication() { return new RandomStandaloneApp(); }

#endif
