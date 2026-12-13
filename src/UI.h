#pragma once

#include "Engine.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <map>
#include <memory>

namespace surface
{

namespace SCol
{
inline const juce::Colour bg { 0xff0e1113 };
inline const juce::Colour panel { 0xff151a1d };
inline const juce::Colour panelAlt { 0xff1a2024 };
inline const juce::Colour line { 0xff252d31 };
inline const juce::Colour text { 0xffd7dee1 };
inline const juce::Colour dim { 0xff7c8a90 };
inline const juce::Colour accent { 0xff2dd4bf };
inline const juce::Colour accentDim { 0xff1d6e66 };
inline const juce::Colour warn { 0xffef6b6b };
} // namespace SCol

juce::Font uiFont (float size, bool bold = false);

class SurfaceLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SurfaceLookAndFeel();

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

class HeaderBar : public juce::Component
{
public:
    HeaderBar();

    std::function<void (int)> onTabSelected;

    void setActiveTab (int index);
    void setStatus (const juce::String& status);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::TextButton tabs[4];
    juce::String statusText;
    int activeTab = 0;
};

class GraphView : public juce::Component
{
public:
    explicit GraphView (Engine&);

    std::function<void (int)> onOpenEditor;
    std::function<void (int)> onRemoveNode;
    std::function<void()> onRequestSettings;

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
    void showNodeMenu (int nodeId);

    Engine& engine;
    juce::TextButton addDevice { "+ Device" };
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

private:
    Engine& engine;
    int nodeId;
    juce::String name;
    juce::Colour accent;
    juce::Slider fader;
    float meterL = 0.0f;
    float meterR = 0.0f;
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

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void rebuildControls();

    Engine& engine;
    juce::Label hint;
    juce::Label pitchLabel;
    juce::Label modLabel;
    juce::OwnedArray<juce::Slider> faders;
    juce::OwnedArray<juce::Label> faderLabels;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<juce::Label> knobLabels;
    juce::OwnedArray<PadButton> pads;
    juce::Slider pitch;
    juce::Slider mod;
    std::unique_ptr<juce::MidiKeyboardComponent> keyboard;

    int currentSelection = -1;
    int currentParamCount = -1;
};

class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (const juce::String& name, juce::AudioProcessorEditor* editor);
    void closeButtonPressed() override { setVisible (false); }
};

class SettingsView : public juce::Component,
                     private juce::Timer
{
public:
    explicit SettingsView (Engine&);

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    Engine& engine;
    juce::AudioDeviceSelectorComponent audio;
    juce::Label audioTitle;
    juce::Label pluginTitle;
    juce::Label pluginInfo;
    juce::Label sessionTitle;
    juce::Label about;
    juce::Label logPath;
    juce::TextButton scan { "Scan plugins" };
    juce::TextButton save { "Save session" };
    juce::TextButton load { "Load session" };
    juce::TextButton fresh { "New session" };
    juce::TextButton openLog { "Open log folder" };
    std::unique_ptr<juce::FileChooser> chooser;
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
    enum Tab { wiring = 0, mix = 1, visual = 2, settings = 3 };

    void setTab (int index);
    void refreshAll();
    void openPluginEditor (int nodeId);
    void closePluginEditor (int nodeId);
    void timerCallback() override;

    Engine& engine;
    HeaderBar header;
    std::unique_ptr<GraphView> graphView;
    std::unique_ptr<MixView> mixView;
    std::unique_ptr<VisualView> visualView;
    std::unique_ptr<SettingsView> settingsView;
    std::map<int, std::unique_ptr<PluginWindow>> pluginWindows;
    int currentTab = 0;
};

} // namespace surface
