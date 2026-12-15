#include "Engine.h"
#include "UI.h"

#include <juce_gui_extra/juce_gui_extra.h>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>

namespace
{
// Windows 11 rounds top-level windows by default, which leaves gaps when maximised
void setSquareWindowCorners (HWND hwnd)
{
    if (hwnd == nullptr)
        return;

    using SetAttributeFn = HRESULT (WINAPI*) (HWND, DWORD, LPCVOID, DWORD);
    static auto setAttribute = [] () -> SetAttributeFn
    {
        if (auto* dwm = LoadLibraryW (L"dwmapi.dll"))
            return reinterpret_cast<SetAttributeFn> (GetProcAddress (dwm, "DwmSetWindowAttribute"));

        return nullptr;
    }();

    if (setAttribute == nullptr)
        return;

    const DWORD cornerPreference = 1;   // DWMWCP_DONOTROUND
    setAttribute (hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */,
                  &cornerPreference, sizeof (cornerPreference));
}
} // namespace
#endif

namespace surface
{

// The window content. It exists so the interface can be scaled without using
// Desktop::setGlobalScaleFactor, which would also scale hosted plugin windows
// (and deadlock JUCE 8 editors such as KORG TRITON). A plain Component is used
// rather than DocumentWindow content because ResizableWindow re-fits its content
// whenever the content resizes, which would fight the scaling.
class ZoomHost : public juce::Component
{
public:
    explicit ZoomHost (Engine& engine)
        : inner (engine)
    {
        setOpaque (true);
        addAndMakeVisible (inner);
    }

    void setZoom (float newZoom)
    {
        zoom = juce::jlimit (0.75f, 1.75f, newZoom);
        resized();
    }

    void paint (juce::Graphics& g) override { g.fillAll (SCol::bg); }

    void resized() override
    {
        const float scale = zoom > 0.01f ? zoom : 1.0f;

        inner.setTransform (juce::AffineTransform::scale (scale));
        inner.setBounds (0, 0,
                         juce::jmax (1, juce::roundToInt ((float) getWidth() / scale)),
                         juce::jmax (1, juce::roundToInt ((float) getHeight() / scale)));
    }

    MainComponent& getInner() noexcept { return inner; }

private:
    MainComponent inner;
    float zoom = 1.0f;
};

class MainWindow : public juce::DocumentWindow,
                   public WindowHost
{
public:
    explicit MainWindow (Engine& e)
        : DocumentWindow ("Surface", SCol::bg, DocumentWindow::allButtons),
          engine (e)
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);

        auto host = std::make_unique<ZoomHost> (engine);
        zoomHost = host.get();
        setContentOwned (host.release(), true);

        setResizable (true, false);
        setResizeLimits (1000, 620, 8000, 6000);
        setDropShadowEnabled (true);

        // our zoom is applied to the content only. Using a global scale factor
        // scales hosted plugin windows too, and a JUCE 8 plugin such as KORG
        // TRITON deadlocks when its editor peer is created at a non-1.0 scale.
        // the 1.0 layout is a fixed 1280 x 800 stage scaled to the window, so the
        // old whole-UI zoom is always 1.0 now
        zoom = 1.0f;
        zoomHost->setZoom (zoom);

        auto area = workingArea();
        juce::Logger::writeToLog ("[surface] logical work area " + area.toString());

        const int defaultWidth = juce::jlimit (690, juce::jmax (690, area.getWidth() - 20), 1280);
        const int defaultHeight = juce::jlimit (360, juce::jmax (360, area.getHeight() - 20), 800);

        auto saved = loadPlacement();

        // restore on the monitor the window was last on, not always the primary
        if (! saved.isEmpty())
        {
            if (auto* display = juce::Desktop::getInstance().getDisplays()
                                    .getDisplayForRect (saved))
            {
                const auto bounds = display->userBounds.toNearestInt();
                saved.setX (juce::jlimit (bounds.getX(), juce::jmax (bounds.getX(), bounds.getRight() - saved.getWidth()), saved.getX()));
                saved.setY (juce::jlimit (bounds.getY(), juce::jmax (bounds.getY(), bounds.getBottom() - saved.getHeight()), saved.getY()));
            }
        }

        if (saved.isEmpty())
            saved = juce::Rectangle<int> (area.getX() + (area.getWidth() - defaultWidth) / 2,
                                          area.getY() + (area.getHeight() - defaultHeight) / 2,
                                          defaultWidth, defaultHeight);

        setBounds (saved);
        setVisible (true);
        clampToWorkArea();

       #if JUCE_WINDOWS
        setSquareWindowCorners (static_cast<HWND> (getWindowHandle()));
       #endif

        juce::Logger::writeToLog ("[surface] window " + juce::String (getWidth()) + "x"
                                  + juce::String (getHeight()));
    }

    void paint (juce::Graphics& g) override
    {
        // no window border or rounded frame: maximised fills the work area cleanly
        g.fillAll (SCol::bg);
    }

    ~MainWindow() override
    {
        savePlacement();
    }

    void minimiseWindow() override
    {
       #if JUCE_WINDOWS
        if (auto* hwnd = static_cast<HWND> (getWindowHandle()))
            ShowWindow (hwnd, SW_MINIMIZE);
       #endif
    }

    void toggleMaximise() override
    {
       #if JUCE_WINDOWS
        if (auto* hwnd = static_cast<HWND> (getWindowHandle()))
        {
            if (IsZoomed (hwnd))
            {
                ShowWindow (hwnd, SW_RESTORE);
                maximised = false;
                setDropShadowEnabled (true);
            }
            else
            {
                restoreBounds = getBounds();
                ShowWindow (hwnd, SW_MAXIMIZE);
                maximised = true;
                setDropShadowEnabled (false);   // no shadow gap when maximised
            }

            return;
        }
       #endif

        if (maximised)
        {
            maximised = false;
            setDropShadowEnabled (true);
            setBounds (restoreBounds.isEmpty() ? workingArea() : restoreBounds);
            clampToWorkArea();
            return;
        }

        restoreBounds = getBounds();
        maximised = true;
        setBounds (workingArea());
        clampToWorkArea();
    }

    void closeWindow() override
    {
        // the marker is what tells the next launch this exit was deliberate
        engine.markCleanExit();

        if (auto* app = juce::JUCEApplication::getInstance())
            app->systemRequestedQuit();
    }

    void setUiZoom (float newZoom) override
    {
        zoom = 1.0f;
        AppConfig::get().zoom = zoom;
        AppConfig::get().save();

        if (zoomHost != nullptr)
            zoomHost->setZoom (zoom);

        // keep the window fully on screen after the interface changes size
        const auto area = workingArea();
        const int width = juce::jlimit (690, juce::jmax (690, area.getWidth() - 20), getWidth());
        const int height = juce::jlimit (360, juce::jmax (360, area.getHeight() - 20), getHeight());

        setBounds (juce::Rectangle<int> (area.getX() + (area.getWidth() - width) / 2,
                                         area.getY() + (area.getHeight() - height) / 2,
                                         width, height));
        clampToWorkArea();
    }

    void closeButtonPressed() override
    {
        closeWindow();
    }

    void clampToWorkArea()
    {
       #if JUCE_WINDOWS
        auto* peer = getPeer();

        if (peer == nullptr)
            return;

        auto* hwnd = static_cast<HWND> (peer->getNativeHandle());
        RECT r {};

        if (! GetWindowRect (hwnd, &r))
            return;

        MONITORINFO info {};
        info.cbSize = sizeof (info);

        if (! GetMonitorInfo (MonitorFromWindow (hwnd, MONITOR_DEFAULTTONEAREST), &info))
            return;

        const auto work = info.rcWork;
        int w = r.right - r.left;
        int h = r.bottom - r.top;
        int x = r.left;
        int y = r.top;
        bool changed = false;

        if (w > work.right - work.left) { w = work.right - work.left; changed = true; }
        if (h > work.bottom - work.top) { h = work.bottom - work.top; changed = true; }
        if (x < work.left || x + w > work.right) { x = work.left + (work.right - work.left - w) / 2; changed = true; }
        if (y < work.top || y + h > work.bottom) { y = work.top + (work.bottom - work.top - h) / 2; changed = true; }

        juce::Logger::writeToLog ("[surface] frame " + juce::String (w) + "x" + juce::String (h)
                                  + " at " + juce::String (x) + "," + juce::String (y)
                                  + " in work area " + juce::String (work.left) + ","
                                  + juce::String (work.top) + " "
                                  + juce::String (work.right - work.left) + "x"
                                  + juce::String (work.bottom - work.top));

        if (changed)
            SetWindowPos (hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
       #endif
    }

private:
    // logical pixels, excluding the taskbar
    juce::Rectangle<int> workingArea() const
    {
        auto& displays = juce::Desktop::getInstance().getDisplays();

        auto* display = displays.getDisplayForPoint (getBounds().getCentre());

        if (display == nullptr)
            display = displays.getPrimaryDisplay();

        if (display != nullptr)
        {
            auto area = display->userBounds.toNearestInt();

            if (area.isEmpty())
                area = display->logicalBounds.toNearestInt();

            if (! area.isEmpty())
                return area;
        }

        return { 0, 0, 1280, 720 };
    }

    juce::File placementFile() const
    {
        return engine.getAppDir().getChildFile ("window.txt");
    }

    juce::Rectangle<int> loadPlacement() const
    {
        if (! AppConfig::get().rememberWindow)
            return {};

        const auto file = placementFile();

        if (! file.existsAsFile())
            return {};

        juce::StringArray parts;
        parts.addTokens (file.loadFileAsString().trim(), " ", "");

        if (parts.size() != 4)
            return {};

        const juce::Rectangle<int> saved (parts[0].getIntValue(), parts[1].getIntValue(),
                                          parts[2].getIntValue(), parts[3].getIntValue());

        if (saved.getWidth() < 690 || saved.getHeight() < 360)
            return {};

        return saved;
    }

    void savePlacement()
    {
        if (! AppConfig::get().rememberWindow)
            return;

       #if JUCE_WINDOWS
        if (auto* hwnd = static_cast<HWND> (getWindowHandle()))
            if (IsZoomed (hwnd))
                return;
       #endif

        if (maximised)
            return;

        const auto b = getBounds();
        placementFile().replaceWithText (juce::String (b.getX()) + " " + juce::String (b.getY()) + " "
                                         + juce::String (b.getWidth()) + " "
                                         + juce::String (b.getHeight()));
    }

    Engine& engine;
    float zoom = 1.0f;
    ZoomHost* zoomHost = nullptr;
    juce::Rectangle<int> restoreBounds;
    bool maximised = false;
};

class SurfaceApplication : public juce::JUCEApplication
{
public:
    SurfaceApplication() = default;

    const juce::String getApplicationName() override { return "Surface"; }
    const juce::String getApplicationVersion() override { return appVersionString(); }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        logger.reset (juce::FileLogger::createDefaultAppLogger ("Surface", "surface.log",
                                                               "Surface " + appVersionString() + " started", 512 * 1024));

        if (logger != nullptr)
            juce::Logger::setCurrentLogger (logger.get());

        juce::Logger::writeToLog ("[surface] initialising");

        auto& config = AppConfig::get();

        applyTheme (config.lightMode);
         
        look = std::make_unique<SurfaceLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (look.get());

        // a .srf / .surface / .ivory file on the command line opens after the window is built
        {
            const auto tokens = juce::StringArray::fromTokens (commandLine, true);

            for (const auto& token : tokens)
            {
                const auto trimmed = token.trim().unquoted();
                const juce::File f (trimmed);

                if (f.hasFileExtension ("srf") || f.hasFileExtension ("surface") || f.hasFileExtension ("ivory"))
                {
                    pendingOpenFile() = f.getFullPathName();
                    break;
                }
            }
        }

        // deliberately NOT Desktop::setGlobalScaleFactor: our zoom must not
        // reach hosted plugin windows, or JUCE 8 plugins such as KORG TRITON
        // deadlock while creating their editor peer.

        engine = std::make_unique<Engine>();
        engine->setAutoEnableMidiInputs (config.autoEnableMidiInputs);
        mainWindow = std::make_unique<MainWindow> (*engine);
        engine->startAudio();

        if (config.scanAtStartup)
            engine->scanPlugins ([] {});

        juce::Logger::writeToLog ("[surface] ready");
    }

    void shutdown() override
    {
        if (engine != nullptr)
        {
            engine->markCleanExit();
            engine->stopAudio();
        }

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
