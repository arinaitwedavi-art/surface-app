#pragma once

#include "Engine.h"
#include "AndroidLink.h"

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
inline juce::Colour bg { 0xff050709 };
inline juce::Colour panel { 0xff0b0f12 };
inline juce::Colour panelAlt { 0xff12181d };
inline juce::Colour line { 0xff1a2228 };
inline juce::Colour text { 0xffe7edf0 };
inline juce::Colour dim { 0xff76838a };
inline juce::Colour accent { 0xff2dd4bf };
inline juce::Colour accentDim { 0xff1d6e66 };
inline juce::Colour warn { 0xffef6b6b };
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
    int density = 1;   // 0 compact, 1 normal, 2 roomy
    bool pluginWindowsOnTop = false;
    bool fitPluginWindows = true;
    int sensitivity = 1;   // 0 fine, 1 normal, 2 coarse
    bool autoEnableMidiInputs = true;
    int lastTab = 0;
    juce::String lastSessionFile;
};

class WindowHost
{
public:
    virtual ~WindowHost() = default;

    virtual void minimiseWindow() = 0;
    virtual void toggleMaximise() = 0;
    virtual void closeWindow() = 0;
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

class HeaderBar : public juce::Component,
                  private juce::Timer
{
public:
    HeaderBar();

    std::function<void (int)> onTabSelected;
    std::function<void()> onPanic;

    void setActiveTab (int index);
    void setStatus (const juce::String& status);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;

    juce::TextButton tabs[5];
    juce::TextButton panicButton { "PANIC" };
    WindowButton minimiseButton { WindowButton::Kind::minimise };
    WindowButton maximiseButton { WindowButton::Kind::maximise };
    WindowButton closeButton { WindowButton::Kind::close };
    juce::String statusText;
    juce::ComponentDragger dragger;
    int activeTab = 0;
    float indicatorX = 0.0f;
    float indicatorTarget = 0.0f;
};

class GraphView : public juce::Component
{
public:
    explicit GraphView (Engine&);

    std::function<void (int)> onOpenEditor;
    std::function<void (int)> onRemoveNode;
    std::function<void (int)> onShowControls;
    std::function<void()> onRequestSettings;
    std::function<void()> onAddDevice;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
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
    juce::TextButton scanButton { "Scan" };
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
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    bool isMaster() const noexcept { return nodeId < 0; }
    void showStripMenu();

    Engine& engine;
    int nodeId;
    juce::String name;
    juce::Colour accent;
    juce::Slider fader;
    juce::TextButton muteButton { "M" };
    juce::TextButton soloButton { "S" };
    float meterL = 0.0f;
    float meterR = 0.0f;
    float holdL = 0.0f;
    float holdR = 0.0f;
    int holdFrames = 0;
};

class MixView : public juce::Component,
                private juce::Timer
{
public:
    explicit MixView (Engine&);

    void rebuild();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Engine& engine;
    juce::OwnedArray<ChannelStrip> strips;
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

class VisualView : public juce::Component,
                   private juce::Timer
{
public:
    explicit VisualView (Engine&);
    ~VisualView() override;

    std::function<void (int)> onOpenEditor;
    std::function<void()> onLayoutChanged;
    std::function<void (const juce::String& id, int ch, int cc)> onPhoneLearned;

    void refresh();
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
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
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
    };

    void timerCallback() override;
    void makeDefaultWidgets();
    int widgetAt (juce::Point<int>) const;
    Widget* findWidget (int id);
    void paintWidget (juce::Graphics&, const Widget&, bool selected);
    void setWidgetValue (int index, float newValue);
    void syncFromPlugin();
    void addWidget (Widget::Type type);
    void removeSelectedWidget();
    void renameWidget (int id);
    void applyPairMute (Widget& button);
    int widgetIndex (int id) const;
    void updateInspector();
    void rebuildDeviceList();
    void rebuildParameterList();
    bool startParameterLearn (int widgetId, int nodeId);
    void refreshSelectionText();
    void saveLayout();
    bool loadLayout();

    Engine& engine;

    std::vector<Widget> widgets;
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
    mutable std::map<int, float> lastSentValues;
    mutable std::map<int, juce::int64> phoneTouchMs;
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
    juce::Rectangle<int> performArea;
    juce::Rectangle<int> keyboardArea;
    juce::Rectangle<int> inspectorArea;

    juce::TextButton editButton { "Edit" };
    juce::Label hint;
    juce::Label inspectorStatus;

    juce::TextButton tabButtons[4];
    juce::TextButton addFaderButton { "+ Fader" };
    juce::TextButton addKnobButton { "+ Knob" };
    juce::TextButton addButtonButton { "+ Button" };
    juce::TextButton addLabelButton { "+ Label" };
    juce::TextButton deleteWidget { "Delete" };
    juce::TextButton duplicateWidget { "Duplicate" };

    juce::ComboBox deviceBox;      // which plugin this widget controls (replaces the hidden fallback)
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

    void closeButtonPressed() override { setVisible (false); }

private:
    void fitToWorkArea (bool centreIfUnplaced);
    void clampInsideWorkArea();
    void savePlacement() const;
    juce::Rectangle<int> loadPlacement() const;
    static juce::File placementFile();

    juce::String placementKey;
    bool placementReady = false;
};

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
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int lastRowSelected) override;

private:
    void rebuild();
    void addRow (int row);

    Engine& engine;
    juce::TextEditor search;
    juce::ListBox list { "devices", nullptr };
    juce::TextButton scanButton { "Scan" };
    juce::TextButton closeButton { "Close" };
    juce::Array<juce::PluginDescription> types;
    std::vector<int> filtered;
    juce::Rectangle<int> panelBounds;
};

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

class SettingsView : public juce::Component,
                     private juce::Timer
{
public:
    explicit SettingsView (Engine&);

    std::function<void (bool saveAs)> onSaveSession;
    std::function<void()> onLoadSession;
    std::function<void()> onNewSession;
    std::function<void()> onPluginOnTopChanged;

    void setSessionFile (const juce::File& file);
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Section { audioSection, midiSection, routingSection, pluginsSection,
                   appearanceSection, sessionSection, shortcutsSection, aboutSection };

    void timerCallback() override;
    void showSection (int index);
    void applyAppearance();
    void rebuildMidiInputs();
    void rebuildPluginPaths();
    juce::Rectangle<int> contentArea() const;

    Engine& engine;
    juce::TextButton nav[8];
    int section = audioSection;

    std::unique_ptr<PartsView> routing;
    juce::Label shortcutsInfo;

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
    juce::ComboBox midiOutput;
    juce::StringArray midiOutputIds;
    juce::TextButton midiRefresh { "Rescan" };
    juce::ToggleButton autoMidiInputs { "Enable every MIDI input at launch" };
    juce::TextButton panicButton { "Panic" };
    juce::TextButton clearMidiMappings { "Clear mappings" };

    juce::TextButton scan { "Scan plugins" };
    juce::TextButton clearPlugins { "Clear list" };
    juce::ToggleButton scanAtLaunch { "Scan for plugins at launch" };
    juce::ToggleButton pluginOnTop { "Keep plugin windows on top" };
    juce::ToggleButton fitPluginWindows { "Scale plugin windows to fit the screen" };
    juce::ComboBox sensitivityBox;
    juce::ComboBox pluginPathBox;
    juce::TextButton addPluginPath { "Add folder..." };
    juce::TextButton removePluginPath { "Remove" };
    std::unique_ptr<juce::FileChooser> pathChooser;

    juce::TextButton accentButtons[numAccentPresets];
    juce::ComboBox zoomBox;
    juce::ToggleButton rememberWindow { "Remember window position and size" };
    juce::ToggleButton lightModeToggle { "Light interface" };
    juce::ComboBox densityBox;

    juce::TextButton save { "Save" };
    juce::TextButton saveAs { "Save as..." };
    juce::TextButton load { "Load..." };
    juce::TextButton fresh { "New session" };

    juce::TextButton openDataFolder { "Open data folder" };
    juce::TextButton openLog { "Open log" };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::File sessionFile;
};

class MetronomeView : public juce::Component
{
public:
    explicit MetronomeView (Engine&);

    void refresh();
    void rebuildStyles();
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
    std::shared_ptr<juce::FileChooser> clickChooser;
    std::shared_ptr<juce::FileChooser> patternChooser;
    juce::String pendingName;
    juce::File pendingClick;
};

class MainComponent : public juce::Component,
                      private juce::Timer
{
public:
    explicit MainComponent (Engine&);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum Tab { wiring = 0, mix = 1, visual = 2, metronome = 3, settings = 4 };

    void setTab (int index);
    void refreshAll();
    void refreshAndroidLayout();
    void flushAndroidLayout();
    void openPluginEditor (int nodeId);
    void closePluginEditor (int nodeId);
    void openDeviceBrowser();
    void saveSession (bool saveAs);
    void loadSession();
    void newSession();
    void timerCallback() override;

    Engine& engine;
    HeaderBar header;
    std::unique_ptr<GraphView> graphView;
    std::unique_ptr<MixView> mixView;
    std::unique_ptr<VisualView> visualView;
    std::unique_ptr<MetronomeView> metronomeView;
    std::unique_ptr<AndroidLink> link;
    juce::String androidLayoutCache;
    juce::CriticalSection androidCacheLock;
    int lastSentRevision = -1;
    bool androidLayoutPending = false;
    juce::int64 lastLayoutSendMs = 0;
    std::unique_ptr<SettingsView> settingsView;
    std::unique_ptr<DeviceBrowser> deviceBrowser;
    std::map<int, std::unique_ptr<PluginWindow>> pluginWindows;
    juce::File sessionFile;
    int currentTab = 0;
};

} // namespace surface
