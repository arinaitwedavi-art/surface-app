#include "Engine.h"
#include "UI.h"

#include <juce_gui_extra/juce_gui_extra.h>

namespace surface
{

class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (Engine& engine)
        : DocumentWindow ("Surface", SCol::bg, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new MainComponent (engine), true);

        auto area = juce::Rectangle<int> (0, 0, 1280, 720);

        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = display->userArea;

        const int width = juce::jlimit (720, juce::jmax (720, area.getWidth() - 24), 1180);
        const int height = juce::jlimit (480, juce::jmax (480, area.getHeight() - 24), 700);

        setResizeLimits (720, 480, 8000, 6000);
        centreWithSize (width, height);
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class SurfaceApplication : public juce::JUCEApplication
{
public:
    SurfaceApplication() = default;

    const juce::String getApplicationName() override { return "Surface"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        logger.reset (juce::FileLogger::createDefaultAppLogger ("Surface", "surface.log",
                                                               "Surface 0.1 started", 512 * 1024));

        if (logger != nullptr)
            juce::Logger::setCurrentLogger (logger.get());

        juce::Logger::writeToLog ("[surface] initialising");

        look = std::make_unique<SurfaceLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (look.get());

        engine = std::make_unique<Engine>();
        mainWindow = std::make_unique<MainWindow> (*engine);
        engine->startAudio();

        juce::Logger::writeToLog ("[surface] ready");
    }

    void shutdown() override
    {
        if (engine != nullptr)
            engine->stopAudio();

        mainWindow = nullptr;
        engine = nullptr;

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        look = nullptr;

        juce::Logger::setCurrentLogger (nullptr);
        logger = nullptr;
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    std::unique_ptr<juce::FileLogger> logger;
    std::unique_ptr<SurfaceLookAndFeel> look;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<MainWindow> mainWindow;
};

} // namespace surface

START_JUCE_APPLICATION (surface::SurfaceApplication)
