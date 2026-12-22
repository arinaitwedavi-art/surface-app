#pragma once

#include "Engine.h"
#include "AndroidLink.h"
#include "Theme.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_data_structures/juce_data_structures.h>

#include <map>
#include <memory>
#include <vector>

namespace surface
{

namespace SCol
{
inline float uiScale = 1.0f;   // density multiplier applied to every font
// legacy names, filled from the Theme roles so older paint code keeps compiling
inline juce::Colour bg { 0xff15181d };
inline juce::Colour panel { 0xff1b2026 };
inline juce::Colour panelAlt { 0xff232a32 };
inline juce::Colour line { 0xff2e3640 };
inline juce::Colour text { 0xffeef2f6 };
inline juce::Colour dim { 0xff8d99a6 };
inline juce::Colour accent { 0xff7aa2ff };
inline juce::Colour accentDim { 0xff5a7ad0 };
inline juce::Colour warn { 0xfff07178 };
// roles
inline juce::Colour primary { 0xff7aa2ff };
inline juce::Colour secondary { 0xff2c343e };
inline juce::Colour tertiary { 0xffffcb6b };
inline juce::Colour background { 0xff15181d };
inline juce::Colour surface { 0xff232a32 };
inline juce::Colour border { 0xff2e3640 };
inline juce::Colour muted { 0xff8d99a6 };
inline juce::Colour success { 0xff4ade80 };
inline juce::Colour danger { 0xfff07178 };
inline juce::Colour mute { 0xffe0483f };
inline juce::Colour solo { 0xffe08b2f };
inline juce::Colour panic { 0xffdc2626 };
inline juce::Colour panicPressed { 0xffb91c1c };
} // namespace SCol

void applyTheme (bool lightMode);

// re-applies palette colours to components that captured a colour when they were built
void restyleTree (juce::Component& root);

struct AccentPreset
{
    const char* name;
    juce::uint32 accent;
    juce::uint32 dim;
};

constexpr int numAccentPresets = 5;

const AccentPreset& getAccentPreset (int index);
void applyAccent (int index);

// the file passed on the command line (.srf/.surface/.ivory), if any
juce::String& pendingOpenFile();

struct AppConfig
{
    static AppConfig& get();

    void load();
    void save();

    float zoom = 1.0f;
    int accent = 0;
    bool scanAtStartup = false;
    bool rememberWindow = true;
    int midiChannelFilter = 0;
    int midiTranspose = 0;
    int velocityCurve = 0;
    bool lightMode = false;
    int density = 1;   // kept for the settings file; the redesign uses 1
    bool pluginWindowsOnTop = false;
    bool mainWindowOnTop = false;
    bool fitPluginWindows = true;
    int sensitivity = 1;   // 0 fine, 1 normal, 2 coarse
    bool autoEnableMidiInputs = true;
    int lastTab = 0;
    juce::String lastSessionFile;
    bool animationsOn = true;
    bool performanceMode = false;   // extra CPU/GPU savings for live playing
    int fineFaders = 0;   // 0 off, 1 quick, 2 medium, 3 smooth, 4 smooth +, 5 smooth ++
    juce::String rhythmStylePath;
    bool rhythmFadersOpen = false;
    int rhythmReverbPreset = 3;   // Studio
    bool showHoverHints = true;
    bool welcomeSeen = false;
    bool keyboardVisible = true;
    bool sidebarCollapsed = false;
    bool followClock = false;
    bool sendClock = false;
    int countInBars = 0;
    juce::String favouritePlugins;
};

class WindowHost
{
public:
    virtual ~WindowHost() = default;

    virtual void minimiseWindow() = 0;
    virtual void toggleMaximise() = 0;
    virtual void closeWindow() = 0;
    virtual void setAppWindowAlwaysOnTop (bool shouldBeOnTop) = 0;
    virtual void setWindowLightTheme (bool light) = 0;
    virtual void setUiZoom (float zoom) = 0;
};

juce::Font uiFont (float size, bool bold = false);

class SurfaceLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SurfaceLookAndFeel();

    void refreshColours();

    juce::Font getTextButtonFont (juce::TextButton&, int height) override;
    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted,
                         bool shouldDrawButtonAsDown) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override;
};

class WindowButton : public juce::Button
{
public:
    enum class Kind { minimise, maximise, close };

    explicit WindowButton (Kind kindToDraw);

    void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

private:
    Kind kind;
};

// the 34 px menu bar at the top of the 1280 x 800 stage
class HeaderBar : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    HeaderBar();

    std::function<void (int)> onMenu;   // 0 File, 1 Edit, 2 View, 3 Devices, 4 Plugins, 5 Tools, 6 Help
    std::function<void()> onPanic;
    std::function<void (bool)> onPerformanceMode;

    void setRigTitle (const juce::String& title);
    void setNativeWindowControls (bool nativeControls);
    void setPerformanceMode (bool enabled);
    void setActiveTab (int) {}
    void setStatus (const juce::String&) {}

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> menuBounds (int index) const;
    juce::String rigTitle;
    int hoverMenu = -1;
    bool nativeWindowControls = false;
    bool performanceMode = false;
    juce::TextButton performanceButton { "Performance" };
    WindowButton minimiseButton { WindowButton::Kind::minimise };
    WindowButton maximiseButton { WindowButton::Kind::maximise };
    WindowButton closeButton { WindowButton::Kind::close };
    juce::ComponentDragger dragger;
};

class NavSidebar : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    NavSidebar();

    std::function<void (int)> onSelect;   // 0 Wiring, 1 Visual, 2 Mix, 3 Settings
    std::function<void()> onToggleCollapse;
    void setSelected (int index) { selected = index; repaint(); }
    void setCollapsed (bool shouldCollapse) { collapsed = shouldCollapse; repaint(); }
    void setPhoneConnected (bool connected)
    {
        if (phoneConnected != connected)
        {
            phoneConnected = connected;
            repaint();
        }
    }
    void setMidiDevices (const juce::StringArray& devices,
                         const juce::StringArray& identifiers,
                         const juce::Array<bool>& inputs,
                         const juce::Array<bool>& active);
    std::function<void (int)> onMidiDeviceClick;
    std::function<void (int)> onMidiDeviceDoubleClick;
    std::function<void()> onPhoneDoubleClick;
    bool isCollapsed() const noexcept { return collapsed; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Rectangle<int> itemBounds (int i) const;
    juce::Rectangle<int> toggleBounds() const;
    juce::Rectangle<int> midiDevicesBounds() const;
    juce::Rectangle<int> phoneBounds() const;
    int selected = 0;
    int hover = -1;
    int hoveredMidiDevice = -1;
    int hoverToggle = 0;
    int lastMidiClickRow = -1;
    juce::uint32 lastMidiClickMs = 0;
    juce::uint32 lastPhoneClickMs = 0;
    bool collapsed = false;
    bool phoneConnected = false;
    juce::StringArray midiDevices;
    juce::StringArray midiDeviceIdentifiers;
    juce::Array<bool> midiDeviceInputs;
    juce::Array<bool> midiDeviceActive;
    int midiDeviceScrollOffset = 0;
};

class StatusBar : public juce::Component
{
public:
    StatusBar();
    void setState (const juce::String& leftText, const juce::String& rightText,
                   bool midiActivity, const juce::String& hoverHint = {});
    void paint (juce::Graphics&) override;

private:
    juce::String left;
    juce::String right;
    juce::String hoverHint;
    bool midi = false;
};

class GraphView : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    explicit GraphView (Engine&);

    std::function<void (int)> onOpenEditor;
    std::function<void (int)> onOpenMidiInputSettings;
    std::function<void (int)> onRemoveNode;
    std::function<void (int)> onShowControls;
    std::function<void()> onRequestSettings;
    std::function<void()> onAddDevice;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Hit
    {
        int node = -1;
        int port = 0;
    };

    Hit hitTest (juce::Point<int> position) const;
    juce::Rectangle<int> nodeBounds (int nodeId) const;
    juce::Point<int> inputPort (int nodeId) const;
    juce::Point<int> outputPort (int nodeId) const;
    void paintNode (juce::Graphics&, Node&, bool selected);
    void showAddMenu();
    void showAddMenu (juce::Point<int> screenPosition);
    void showNodeMenu (int nodeId, juce::Point<int> screenPosition);
    void showCanvasMenu (juce::Point<int> screenPosition);
    void renameNode (int nodeId);
    void arrangeNodes();

    Engine& engine;
    juce::TextButton addDevice { "+ Device" };
    juce::TextButton scanButton { "Scan plugins" };
    int draggingNode = -1;
    juce::Point<int> dragOffset;
    int cableFrom = -1;
    juce::Point<int> cableEnd;
    int selectedNodeId = -1;

    static constexpr int nodeWidth = 168;
    static constexpr int nodeHeight = 72;
};

class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (Engine&, int nodeId);

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    bool isMaster() const noexcept { return nodeId < 0; }
    void showStripMenu();
    void setGainTarget (float gain);
    void applyCurrentGain();
    void setGainFromMouse (const juce::MouseEvent&);

    Engine& engine;
    int nodeId;
    juce::String name;
    juce::Colour accent;
    juce::Slider fader;
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    float currentGain = 0.0f;
    float targetGain = 0.0f;
    double lastSmoothMs = 0.0;
    bool draggingFader = false;
    float meterL = 0.0f;
    float meterR = 0.0f;
    float holdL = 0.0f;
    float holdR = 0.0f;
    int holdFrames = 0;
};

class MetronomeView;

class MixView : public juce::Component,
                private juce::Timer
{
public:
    explicit MixView (Engine&);

    void rebuild();
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Engine& engine;
    juce::OwnedArray<ChannelStrip> strips;
};

class RhythmView : public juce::Component,
                   private juce::Timer
{
public:
    explicit RhythmView (Engine&);
    ~RhythmView() override;

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    // Surface link (Android phone) integration. All of these run on the
    // message thread: the link marshals actions with callAsync.
    void ensureLibraryScanned();
    juce::String buildLinkStateJson() const;
    juce::String buildLinkLibraryJson() const;
    int getLibraryRevision() const noexcept { return libraryRevision; }
    void handleLinkAction (const juce::String& jsonLine);

private:
    struct Layout
    {
        bool compact = false;
        int cardX = 0, cardY = 0, cardW = 0, cardH = 0;
        int left = 0, right = 0, innerW = 0;

        juce::Rectangle<int> metTitle, metroToggle, metroLabel, metroStyle;

        juce::Rectangle<int> stylesLabel, loadStyles, categoryLabel, category;
        juce::Rectangle<int> styleLabel, style, search, refresh, importer;

        juce::Rectangle<int> tap, tempoSlider, bpmMinus, bpmEditor, bpmPlus;
        juce::Rectangle<int> reverbLabel, reverbBox;

        int sectionY = 0, sectionH = 68;
        std::array<juce::Rectangle<int>, 12> sectionButtons;

        int transportY = 0;
        juce::Rectangle<int> start, stop, fill, syncStart, levelsToggle;

        juce::Rectangle<int> faderArea;
        juce::Rectangle<int> infoArea;
    };

    Layout computeLayout() const;
    void timerCallback() override;
    void ensureRhythmLibrary();
    void scanStyles();
    void rebuildStyleList (bool keepSelection);
    juce::String categoryForFile (const juce::File&) const;
    void loadSelectedStyle();
    void selectStyleFile (const juce::File& file);
    void rebuildSectionButtons();
    void updatePartButtons();
    void updateTransportControls();
    void loadStyles();
    void unloadStyles();
    void updateStyleControls();
    void commitBpmEditor();
    void applyBpmFromControls (double newBpm);
    void handleTapTempo();
    void showImportMenu();
    void showManageMenu();
    void showManageMetronomeStyles();
    void drawPartFader (juce::Graphics&, int part);
    void drawStylePanel (juce::Graphics&) const;
    juce::Rectangle<int> fadersContentArea() const;
    float gainForLevel (float level) const noexcept;
    void setPartLevel (int part, float newLevel, bool fromMouse);
    int partAtPoint (juce::Point<int> point) const;
    juce::String sanitiseCategoryName (const juce::String& name) const;
    void importFileChooser (const juce::String& categoryName);
    void promptNewCategoryAndImport();
    void importFolderChooser();
    void selectStyleIndex (int index);

    Engine& engine;
    juce::ComboBox categoryBox;
    juce::ComboBox styleBox;
    juce::TextEditor searchBox;
    juce::TextButton refreshStyles { "Refresh" };
    juce::TextButton addFolderButton { "Import..." };
    juce::TextButton loadStylesButton { "Load" };

    juce::TextButton metronomeToggle { "Metronome: Off" };
    juce::ComboBox metroStyleBox;

    juce::TextButton tapButton { "Tap" };
    juce::Slider tempoSlider;
    juce::TextButton bpmDown { "-" };
    juce::TextEditor bpmEditor;
    juce::TextButton bpmUp { "+" };
    juce::ComboBox reverbBox;

    juce::TextButton startButton { "Play" };
    juce::TextButton stopButton { "Stop" };
    juce::TextButton fillButton { "Fill" };
    juce::TextButton syncStartButton { "Sync Start" };
    juce::TextButton levelsToggle { "Levels" };
    juce::OwnedArray<juce::TextButton> introButtons;
    juce::OwnedArray<juce::TextButton> mainButtons;
    juce::OwnedArray<juce::TextButton> endingButtons;
    juce::OwnedArray<juce::TextButton> partButtons;

    std::unique_ptr<juce::FileChooser> folderChooser;
    std::vector<juce::File> styleFiles;
    juce::StringArray categories;
    std::vector<int> filteredStyles;
    int currentStyleFileIndex = -1;

    std::array<float, numRhythmParts> partLevels;
    std::array<float, numRhythmParts> partTargets;
    std::array<bool, numRhythmParts> partSlewing;
    std::array<juce::Rectangle<int>, numRhythmParts> partTanks;
    std::array<int, 4> introSectionIndex;
    std::array<int, 4> mainSectionIndex;
    std::array<int, 4> endingSectionIndex;
    int fillSectionIndex = -1;
    int draggingPart = -1;
    int touchFxPart = -1;
    bool touchFxDown = false;
    float touchFxX = 0.0f;
    float touchFxY = 0.0f;
    double touchFxStartMs = 0.0;
    double touchFxEndMs = 0.0;
    double lastFineMs = 0.0;
    bool levelsOpen = false;
    bool stylesLoaded = false;
    bool stylesScanned = false;
    bool updatingControls = false;
    bool updatingBpm = false;
    std::vector<double> tapTimes;
    double lastTapMs = 0.0;
    bool lastPlaying = false;
    bool lastMetronome = false;
    bool lastStopPending = false;
    bool lastSyncArmed = false;
    int lastCurrentSection = -2;
    int lastMainIndex = -1;
    int lastBlinkPhase = -1;
    int lastBpm = -1;
    juce::String lastStyleName;
    int libraryRevision = 0;
    bool debugRhythm = false;
    double lastRhythmDebugMs = 0.0;
    int lastRhythmTriggered = 0;
    float debugPeakMax = 0.0f;
};

class PadButton : public juce::Component
{
public:
    PadButton (juce::MidiKeyboardState&, int midiNote);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::MidiKeyboardState& state;
    int note;
    bool active = false;
};

// modal colour picker with hex field and "Use theme colour"
class ColourOverrideDialog : public juce::Component,
                             private juce::ChangeListener
{
public:
    ColourOverrideDialog (juce::Colour current, bool hasOverride,
                          std::function<void (juce::Colour, bool useTheme)> onDone);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void finish (juce::Colour colour, bool useTheme);
    juce::ColourSelector selector;
    juce::TextEditor hex;
    juce::TextButton okButton { "OK" };
    juce::TextButton themeButton { "Use theme colour" };
    std::function<void (juce::Colour, bool)> callback;
};

// helper: show the dialog in a DialogWindow
void showColourOverrideDialog (juce::Component* parent, juce::Colour current, bool hasOverride,
                               std::function<void (juce::Colour, bool useTheme)> onDone);

class VisualView : public juce::Component,
                   public juce::SettableTooltipClient,
                   private juce::Timer
{
public:
    explicit VisualView (Engine&);
    ~VisualView() override;

    std::function<void (int)> onOpenEditor;
    std::function<void()> onLayoutChanged;
    std::function<void (const juce::String& id, int ch, int cc)> onPhoneLearned;
    std::function<void (int mode)> onFineFadersChanged;

    void refresh();
    void setFineFadersMode (int mode, bool notify = false);
    int getFineFadersMode() const noexcept { return AppConfig::get().fineFaders; }
    void bindToNode (int nodeId);
    void resetWidgets();
    void setEditMode (bool shouldEdit);
    bool isEditing() const noexcept { return editMode; }

    // MIDI Surface link (LINK-PROTOCOL v1)
    struct AndroidValue
    {
        int id = -1;
        float value = 0.0f;
        juce::String line;
    };

    juce::String buildAndroidLayout (int revision) const;
    std::vector<AndroidValue> buildAndroidValues() const;
    void markAndroidValueSent (int id, float value);
    void applyAndroidSet (const juce::String& id, float value);
    bool beginAndroidLearn (const juce::String& id);

    // keyboard overlay (View menu)
    void setKeyboardVisible (bool shouldShow);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Widget
    {
        enum class Type { fader, knob, button, label };

        int id = 0;
        Type type = Type::fader;
        int nodeId = -1;
        int paramIndex = -1;
        int cc = -1;
        int channel = 1;
        bool showOnPhone = true;
        bool toggle = true;
        int pairId = -1;        // a button mutes the fader it is paired with
        float storedValue = -1.0f;
        juce::String label;
        juce::Rectangle<int> bounds;
        float value = 0.0f;
        int colour = 0;
        juce::uint32 overrideColour = 0;   // 0 = use the theme role (Primary)
    };

    void timerCallback() override;
    void makeDefaultWidgets();
    int widgetAt (juce::Point<int>) const;
    float widgetScaleX() const;
    juce::Point<int> toWidgetCoordinates (juce::Point<int>) const;
    Widget* findWidget (int id);
    void paintWidget (juce::Graphics&, const Widget&, bool selected);
    void paintInspector (juce::Graphics&);
    void setWidgetValue (int index, float newValue);
    void applyWidgetOutput (int index);
    void showFineFadersMenu();
    void updateFineButton();
    void syncFromPlugin();
    void addWidget (Widget::Type type);
    void removeSelectedWidget();
    void renameWidget (int id);
    void applyPairMute (Widget& button);
    bool repairPairings();
    int widgetIndex (int id) const;
    void updateInspector();
    void rebuildDeviceList();
    void rebuildParameterList();
    bool startParameterLearn (int widgetId, int nodeId);
    void refreshSelectionText();
    void saveLayout();
    bool loadLayout();
    void chooseWidgetColour();
    juce::Colour widgetColour (const Widget&) const;

    Engine& engine;

    std::vector<Widget> widgets;
    std::map<int, float> targetValues;   // fine-fader slew targets by widget id
    double lastFineTickMs = 0.0;
    int touchFxWidget = -1;
    juce::Point<float> touchFxPoint;
    double touchFxStartMs = 0.0;
    double touchFxEndMs = 0.0;
    bool touchFxDown = false;
    bool touchFxFromMouse = true;
    int nextWidgetId = 1;
    int selectedWidget = -1;
    int selectedTab = 0;
    bool editMode = false;
    bool layoutLoaded = false;
    bool layoutNeedsScaling = false;

    int draggingWidget = -1;
    bool resizingWidget = false;
    int pressedWidget = -1;
    int guideX = -1;
    int guideY = -1;
    int syncTick = 0;
    mutable std::map<int, float> lastSentValues;
    mutable std::map<int, juce::int64> phoneTouchMs;
    mutable std::map<int, float> displayValues;   // smoothed for the eye only
    float pressGlow = 0.0f;
    int learnTarget = -1;
    juce::String phoneLearnId;   // set when the phone asked to learn
    int learnNodeId = -1;
    bool quickLearning = false;
    double learnStartedMs = 0.0;   // for the 30 second learn timeout
    float inspectorSlide = 0.0f;
    bool animating = false;
    float dragStartValue = 0.0f;
    juce::Point<int> dragStart;
    juce::Rectangle<int> dragBounds;

    juce::Rectangle<int> toolbarArea;
    juce::Rectangle<int> canvasArea;
    juce::Rectangle<int> inspectorArea;
    juce::Rectangle<int> ccRow, labelRow, paramRow, deviceRow, phoneRow;

    juce::TextButton editButton { "Edit" };
    juce::TextButton panicButton { "PANIC" };
    juce::TextButton fineButton { "Fine: Off" };
    juce::TextButton inspectorButton { "Inspector" };
    bool inspectorOpen = false;
    juce::Rectangle<int> cardArea;
    juce::Label hint;
    juce::Label inspectorStatus;

    juce::TextButton tabButtons[4];
    juce::TextButton addFaderButton { "+ Fader" };
    juce::TextButton addKnobButton { "+ Knob" };
    juce::TextButton addButtonButton { "+ Button" };
    juce::TextButton addLabelButton { "+ Label" };
    juce::TextButton deleteWidget { "Delete" };
    juce::TextButton duplicateWidget { "Duplicate" };
    juce::TextButton colourPickerButton { "Colour..." };

    juce::ComboBox deviceBox;
    juce::ComboBox parameterBox;
    juce::TextButton paramLearn { "Learn" };
    juce::TextButton paramClear { "Clear" };

    juce::TextButton midiLearn { "Learn" };
    juce::TextButton midiClear { "Clear" };
    juce::TextButton quickLearn { "Quick learn" };
    juce::ToggleButton showOnPhone { "Show on phone" };

    juce::TextEditor labelEditor;
    juce::TextButton colourButtons[10];
    juce::TextButton applyLabel { "Apply" };
    juce::ToggleButton toggleMode { "Toggle (latching)" };

    juce::Label pitchLabel;
    juce::Label modLabel;
    juce::Slider pitch;
    juce::Slider mod;
    juce::TextButton octaveDown { "Oct -" };
    juce::TextButton octaveUp { "Oct +" };
    int octaveShift = 0;
    std::unique_ptr<juce::MidiKeyboardComponent> keyboard;
};

class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (const juce::String& name, juce::AudioProcessorEditor* editor,
                  bool fitToScreen);
    ~PluginWindow() override;
    void setFitToScreen (bool shouldFit);

    void closeButtonPressed() override { setVisible (false); }

private:
    void fitToWorkArea (bool centreIfUnplaced);
    float fitScaleForCurrentDisplay() const;
    void clampInsideWorkArea();
    void savePlacement() const;
    juce::Rectangle<int> loadPlacement() const;
    static juce::File placementFile();

    juce::String placementKey;
    juce::AudioProcessorEditor* pluginEditor = nullptr;
    int naturalEditorWidth = 0;
    int naturalEditorHeight = 0;
    float appliedEditorScale = 1.0f;
    bool placementReady = false;
    bool fitToScreen = true;
};

// the "Add plugin" dialog (Plugins in the sidebar)
class DeviceBrowser : public juce::Component,
                      private juce::ListBoxModel
{
public:
    explicit DeviceBrowser (Engine&);

    std::function<void()> onClose;

    void show();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    int getNumRows() override;
    void paintListBoxItem (int rowNumber, juce::Graphics&, int width, int height,
                           bool rowIsSelected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int lastRowSelected) override;

private:
    void rebuild();
    void addRow (int row);
    void setFilter (int newFilter);
    bool isFavourite (const juce::PluginDescription&) const;
    void toggleFavourite (const juce::PluginDescription&);

    Engine& engine;
    class SearchEditor;   // defined in UI.cpp (needs to be a member type)
    juce::TextEditor search;
    juce::TextButton filters[4];
    juce::TextButton scanButton { "Scan" };
    juce::TextButton closeButton { "Close" };
    juce::ListBox list { "devices", nullptr };
    juce::Array<juce::PluginDescription> types;
    std::vector<int> filtered;
    int activeFilter = 0;
    juce::Rectangle<int> panelBounds;
    float openAlpha = 1.0f;
};

class MetronomeView;

class PartsView : public juce::Component
{
public:
    explicit PartsView (Engine&);

    void rebuildCombos();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row
    {
        int index = 0;
        juce::ComboBox channel;
        juce::ComboBox device;
    };

    Engine& engine;
    juce::OwnedArray<Row> rows;
    juce::Array<int> deviceIds;
    juce::StringArray deviceNames;
};

class MetronomeView : public juce::Component
{
public:
    explicit MetronomeView (Engine&);

    void refresh();
    void rebuildStyles();
    void setCompactMode (bool shouldBeCompact);
    void setVerticalMode (bool shouldBeVertical);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void promptAddStyle();

    Engine& engine;
    juce::ComboBox styleBox;
    juce::TextButton addStyle { "Add style..." };
    juce::TextButton deleteStyle { "Delete" };
    juce::ToggleButton clickOn { "Click" };
    juce::ToggleButton patternOn { "Hats and bell" };
    juce::ComboBox spacing;
    juce::Slider bpm;
    juce::Slider clickVolume;
    juce::Slider patternVolume;
    juce::TextButton tapTempo { "Tap" };
    juce::ComboBox countInBox;
    juce::ToggleButton followClock { "Follow external MIDI clock" };
    juce::ToggleButton sendClock { "Send MIDI clock" };
    std::shared_ptr<juce::FileChooser> clickChooser;
    std::shared_ptr<juce::FileChooser> patternChooser;
    juce::String pendingName;
    juce::File pendingClick;
    juce::Array<juce::int64> tapTimes;
    bool compactMode = false;
    bool verticalMode = false;
};

class ShortcutsPanel : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
};

class SettingsView : public juce::Component,
                     public juce::SettableTooltipClient,
                     private juce::Timer
{
public:
    explicit SettingsView (Engine&);
    ~SettingsView() override;

    std::function<void (bool saveAs)> onSaveSession;
    std::function<void()> onLoadSession;
    std::function<void()> onNewSession;
    std::function<void()> onPluginOnTopChanged;
    std::function<void()> onPluginFitChanged;
    std::function<void()> onThemeChanged;
    std::function<void()> onResetData;

    void setSessionFile (const juce::File& file);
    void refresh();

    void setAndroidLink (AndroidLink* l) { androidLink = l; }

    void openSection (int index);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    enum Section { audioSection, midiSection, routingSection, pluginsSection,
                   appearanceSection, sessionSection, shortcutsSection,
                   aboutSection, phoneSection, numSections };

    void timerCallback() override;
    void showSection (int index);
    void applyAppearance();
    void rebuildMidiInputs();
    void rebuildPluginPaths();
    void rebuildRoleRows();
    void refreshRoleRows();
    void commitRoleHex (int role);
    void resetAppData();
    juce::Rectangle<int> contentArea() const;

    Engine& engine;
    juce::TextButton nav[numSections];
    int section = audioSection;

    std::unique_ptr<PartsView> routing;
    ShortcutsPanel shortcutsInfo;

    juce::AudioDeviceSelectorComponent audio;
    juce::Label pluginInfo;
    juce::Label sessionInfo;
    juce::Label versionInfo;
    juce::Label audioHint;
    juce::Label midiHint;
    juce::Label midiMonitor;
    juce::Label midiMapInfo;

    juce::OwnedArray<juce::ToggleButton> midiInputButtons;
    juce::StringArray midiInputIds;
    juce::ComboBox midiChannel;
    juce::ComboBox midiTranspose;
    juce::ComboBox midiVelocity;
    juce::OwnedArray<juce::ToggleButton> midiOutputButtons;
    juce::StringArray midiOutputIds;
    juce::TextButton midiRefresh { "Rescan" };
    juce::ToggleButton autoMidiInputs { "Enable every MIDI input at launch" };
    juce::TextButton panicButton { "Panic" };
    juce::TextButton clearMidiMappings { "Clear mappings" };

    juce::TextButton scan { "Scan plugins" };
    juce::TextButton clearPlugins { "Clear list" };
    juce::ToggleButton scanAtLaunch { "Scan for plugins at launch" };
    juce::ToggleButton pluginOnTop { "Keep plugin windows on top" };
    juce::ToggleButton fitPluginWindows { "Scale oversized plugin editors to fit" };
    juce::ComboBox sensitivityBox;
    juce::ComboBox pluginPathBox;
    juce::TextButton addPluginPath { "Add folder..." };
    juce::TextButton removePluginPath { "Remove" };
    std::shared_ptr<juce::FileChooser> pathChooser;

    // appearance: colour role editor
    juce::TextButton roleSwatch[Theme::numRoles];
    juce::TextEditor roleHex[Theme::numRoles];
    juce::TextButton roleReset[Theme::numRoles];
    juce::TextButton resetAllRoles { "Reset all" };
    juce::TextButton exportThemeButton { "Export theme..." };
    juce::TextButton importThemeButton { "Import theme..." };
    juce::ToggleButton animationsToggle { "Subtle animations" };
    juce::ToggleButton hoverHintsToggle { "Show contextual hints in the status bar" };
    juce::TextButton accentButtons[numAccentPresets];
    juce::ComboBox zoomBox;
    juce::ToggleButton rememberWindow { "Remember window position and size" };
    juce::ToggleButton lightModeToggle { "Light interface" };
    juce::ComboBox densityBox;
    std::shared_ptr<juce::FileChooser> themeChooser;

    juce::TextButton save { "Save" };
    juce::TextButton saveAs { "Save as..." };
    juce::TextButton load { "Load..." };
    juce::TextButton fresh { "New session" };

    juce::TextButton openDataFolder { "Open data folder" };
    juce::TextButton openLog { "Open log folder" };
    juce::TextButton resetData { "Reset app data..." };

    // Connect phone (Android link)
    AndroidLink* androidLink = nullptr;
    int phoneAddressIndex = 0;
    juce::TextButton phoneRefresh { "New code" };
    juce::TextButton phoneNextAddress { "Next address" };
    juce::TextButton phoneForget { "Forget paired phones" };
    void paintPhonePanel (juce::Graphics& g);

    std::shared_ptr<juce::FileChooser> chooser;
    juce::File sessionFile;
};

class WelcomeDialog : public juce::Component
{
public:
    WelcomeDialog();

    std::function<void (bool light, bool starterLayout)> onContinue;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    bool light = false;       // dark default
    bool starterLayout = false;
    juce::Rectangle<int> lightRect, darkRect, emptyRect, starterRect, continueRect;
    juce::TextButton continueButton { "Continue" };
};

class PopupHost;

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    explicit MainComponent (Engine&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void requestQuit();

private:
    enum Tab { visual = 0, mix = 1, wiring = 2, settings = 3, rhythm = 4 };

    void setTab (int index);
    void refreshAll();
    void refreshAndroidLayout();
    void flushAndroidLayout();
    void applyPerformanceMode (bool enabled, bool saveToConfig);
    void openPluginEditor (int nodeId);
    void openMidiInputSettings (int nodeId);
    void openMidiInputSettingsForDevice (const juce::String& deviceId, const juce::String& deviceName);
    void openMidiOutputSettings (const juce::String& deviceId, const juce::String& deviceName);
    void openConnectPhonePopup();
    void showPopup (std::unique_ptr<juce::Component> content);
    void closePopup();
    void closePluginEditor (int nodeId);
    void openDeviceBrowser();
    void saveSession (bool saveAs, std::function<void (bool)> onComplete = {});
    void confirmUnsavedChanges (std::function<void (bool)> onResult);
    void startNewSession();
    void loadSession();
    void newSession();
    void showTabMenu (int menuIndex, juce::Component* anchor);
    void showWelcome();
    void startPageFade();
    void applyAnimations();
    bool openSessionFile (const juce::File& file, bool showErrors);
    void timerCallback() override;

    Engine& engine;
    juce::Component stage;
    HeaderBar header;
    NavSidebar sidebar;
    StatusBar statusBar;
    std::unique_ptr<GraphView> graphView;
    std::unique_ptr<MixView> mixView;
    std::unique_ptr<RhythmView> rhythmView;
    std::unique_ptr<VisualView> visualView;
    std::unique_ptr<AndroidLink> link;
    juce::String androidLayoutCache;
    juce::String androidRhythmStateCache;
    juce::String androidRhythmLibraryCache;
    int cachedRhythmLibraryRev = -1;
    juce::String lastLinkRhythmState;
    int lastLinkRhythmLibraryRev = -1;
    juce::CriticalSection androidCacheLock;
    int lastSentRevision = -1;
    bool androidLayoutPending = false;
    juce::int64 lastLayoutSendMs = 0;
    bool lastLinkClient = false;
    int lastLinkMod = -1, lastLinkPitch = -1, lastLinkExpression = -1, lastLinkTranspose = -999;
    bool lastLinkMetroOn = false;
    double lastLinkMetroBpm = -1.0;
    juce::String lastLinkMetroStyle;
    double lastLinkClickVolume = -1.0, lastLinkPatternVolume = -1.0;
    bool lastLinkPatternEnabled = false;
    std::bitset<128> lastLinkNotes;
    std::unique_ptr<SettingsView> settingsView;
    std::unique_ptr<DeviceBrowser> deviceBrowser;
    std::unique_ptr<WelcomeDialog> welcomeDialog;
    std::unique_ptr<PopupHost> popupHost;
    std::map<int, std::unique_ptr<PluginWindow>> pluginWindows;
    juce::File sessionFile;
    int currentTab = 0;
    juce::int64 pageFadeStartMs = 0;
    int pendingFadeTab = -1;
    bool sessionModified = false;
    bool quitPromptOpen = false;
    juce::String cachedAudioStatus;
    juce::int64 lastAudioStatusRefreshMs = 0;
    juce::String cachedMidiDeviceList;
    juce::int64 lastMidiDeviceRefreshMs = 0;
    juce::StringArray cachedMidiDeviceIds;
    juce::StringArray cachedMidiDeviceNames;
    juce::Array<bool> cachedMidiDeviceInputs;
    int performanceTimerTick = 0;
};

} // namespace surface
