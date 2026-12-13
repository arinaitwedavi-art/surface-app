#include "UI.h"

#include <algorithm>
#include <cmath>

namespace surface
{

juce::Font uiFont (float size, bool bold)
{
    return juce::Font (juce::FontOptions ("Segoe UI", size,
                                          bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
namespace
{
const AccentPreset accentPresets[numAccentPresets] =
{
    { "Teal",   0xff2dd4bf, 0xff1d6e66 },
    { "Sky",    0xff38bdf8, 0xff155e75 },
    { "Violet", 0xffa78bfa, 0xff5b4a91 },
    { "Amber",  0xfffbbf24, 0xff8a6a12 },
    { "Rose",   0xfffb7185, 0xff8a3b4a }
};

juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "Surface";
    options.folderName = "Surface";
    options.filenameSuffix = "settings";
    options.osxLibrarySubFolder = "Application Support";
    options.millisecondsBeforeSaving = 400;
    return options;
}
} // namespace

const AccentPreset& getAccentPreset (int index)
{
    return accentPresets[juce::jlimit (0, numAccentPresets - 1, index)];
}

void applyAccent (int index)
{
    const auto& preset = getAccentPreset (index);
    SCol::accent = juce::Colour (preset.accent);
    SCol::accentDim = juce::Colour (preset.dim);

    if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (juce::LookAndFeel::getDefaultLookAndFeel()))
    {
        look->refreshColours();
        look->sendLookAndFeelChange();
    }
}

AppConfig& AppConfig::get()
{
    static AppConfig config;
    static bool loaded = false;

    if (! loaded)
    {
        loaded = true;
        config.load();
    }

    return config;
}

void AppConfig::load()
{
    juce::PropertiesFile file (settingsOptions());

    zoom = (float) file.getDoubleValue ("uiZoom", 1.0);
    accent = file.getIntValue ("accent", 0);
    scanAtStartup = file.getBoolValue ("scanAtStartup", false);
    showCanvasTips = file.getBoolValue ("showCanvasTips", true);
    rememberWindow = file.getBoolValue ("rememberWindow", true);
}

void AppConfig::save()
{
    juce::PropertiesFile file (settingsOptions());

    file.setValue ("uiZoom", (double) zoom);
    file.setValue ("accent", accent);
    file.setValue ("scanAtStartup", scanAtStartup);
    file.setValue ("showCanvasTips", showCanvasTips);
    file.setValue ("rememberWindow", rememberWindow);
    file.saveIfNeeded();
}

//==============================================================================
WindowButton::WindowButton (Kind kindToDraw)
    : Button ({}), kind (kindToDraw)
{
    setSize (42, 28);
}

void WindowButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f, 1.0f);

    if (highlighted || down)
    {
        g.setColour (kind == Kind::close ? SCol::warn.withAlpha (0.85f) : SCol::line);
        g.fillRoundedRectangle (area, 4.0f);
    }

    const auto glyph = juce::Rectangle<float> (10.0f, 10.0f).withCentre (area.getCentre());
    g.setColour (kind == Kind::close && highlighted ? juce::Colours::white : SCol::dim);

    if (kind == Kind::minimise)
    {
        g.drawLine (glyph.getX(), glyph.getCentreY(), glyph.getRight(), glyph.getCentreY(), 1.2f);
    }
    else if (kind == Kind::maximise)
    {
        g.drawRect (glyph.reduced (1.0f), 1.2f);
    }
    else
    {
        g.drawLine (glyph.getX(), glyph.getY(), glyph.getRight(), glyph.getBottom(), 1.2f);
        g.drawLine (glyph.getRight(), glyph.getY(), glyph.getX(), glyph.getBottom(), 1.2f);
    }
}

//==============================================================================
SurfaceLookAndFeel::SurfaceLookAndFeel()
{
    refreshColours();
}

void SurfaceLookAndFeel::refreshColours()
{
    setColour (juce::ResizableWindow::backgroundColourId, SCol::bg);
    setColour (juce::DocumentWindow::textColourId, SCol::text);

    setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    setColour (juce::TextButton::buttonOnColourId, SCol::accentDim);
    setColour (juce::TextButton::textColourOffId, SCol::dim);
    setColour (juce::TextButton::textColourOnId, SCol::text);

    setColour (juce::Label::textColourId, SCol::text);
    setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);

    setColour (juce::ComboBox::backgroundColourId, SCol::panelAlt);
    setColour (juce::ComboBox::outlineColourId, SCol::line);
    setColour (juce::ComboBox::textColourId, SCol::text);
    setColour (juce::ComboBox::arrowColourId, SCol::dim);
    setColour (juce::ComboBox::buttonColourId, SCol::panelAlt);
    setColour (juce::ComboBox::focusedOutlineColourId, SCol::accentDim);

    setColour (juce::PopupMenu::backgroundColourId, SCol::panelAlt);
    setColour (juce::PopupMenu::textColourId, SCol::text);
    setColour (juce::PopupMenu::headerTextColourId, SCol::dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, SCol::accentDim);
    setColour (juce::PopupMenu::highlightedTextColourId, SCol::text);

    setColour (juce::TextEditor::backgroundColourId, SCol::panelAlt);
    setColour (juce::TextEditor::textColourId, SCol::text);
    setColour (juce::TextEditor::outlineColourId, SCol::line);
    setColour (juce::TextEditor::focusedOutlineColourId, SCol::accentDim);
    setColour (juce::TextEditor::highlightColourId, SCol::accent.withAlpha (0.3f));

    setColour (juce::Slider::textBoxTextColourId, SCol::text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::thumbColourId, SCol::accent);
    setColour (juce::Slider::trackColourId, SCol::line);
    setColour (juce::Slider::backgroundColourId, SCol::panelAlt);
    setColour (juce::Slider::rotarySliderFillColourId, SCol::accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, SCol::line);

    setColour (juce::ListBox::backgroundColourId, SCol::panel);
    setColour (juce::ListBox::textColourId, SCol::text);
    setColour (juce::ListBox::outlineColourId, SCol::line);

    setColour (juce::ScrollBar::thumbColourId, SCol::line);
    setColour (juce::ScrollBar::trackColourId, SCol::panel);

    setColour (juce::ToggleButton::textColourId, SCol::text);
    setColour (juce::ToggleButton::tickColourId, SCol::accent);
    setColour (juce::ToggleButton::tickDisabledColourId, SCol::line);

    setColour (juce::AlertWindow::backgroundColourId, SCol::panel);
    setColour (juce::AlertWindow::textColourId, SCol::text);
    setColour (juce::AlertWindow::outlineColourId, SCol::line);
}

juce::Font SurfaceLookAndFeel::getTextButtonFont (juce::TextButton&, int height)
{
    return uiFont (juce::jmin (14.0f, (float) height * 0.55f), true);
}

juce::Font SurfaceLookAndFeel::getLabelFont (juce::Label& label)
{
    const auto size = label.getFont().getHeight();
    return uiFont (size > 0.0f ? size : 13.0f);
}

juce::Font SurfaceLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return uiFont (13.0f);
}

juce::Font SurfaceLookAndFeel::getPopupMenuFont()
{
    return uiFont (13.0f);
}

void SurfaceLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = button.getToggleState() || shouldDrawButtonAsDown;

    g.setColour (on ? SCol::accentDim.withAlpha (0.55f) : backgroundColour);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (on ? SCol::accent.withAlpha (0.55f)
                    : (shouldDrawButtonAsHighlighted ? SCol::dim.withAlpha (0.5f)
                                                     : SCol::line));
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}

void SurfaceLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                         bool, bool)
{
    const bool on = button.getToggleState();
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (on ? SCol::text : button.findColour (juce::TextButton::textColourOffId));
    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (6, 0),
                      juce::Justification::centred, 1);
}

void SurfaceLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    juce::ignoreUnused (slider);

    const bool vertical = (style == juce::Slider::LinearVertical
                           || style == juce::Slider::LinearBarVertical);

    if (vertical)
    {
        const float cx = (float) x + (float) width * 0.5f;
        const float top = (float) y + 6.0f;
        const float bottom = (float) y + (float) height - 6.0f;

        g.setColour (SCol::line);
        g.fillRect (cx - 1.0f, top, 2.0f, bottom - top);

        g.setColour (SCol::accent.withAlpha (0.75f));
        g.fillRect (cx - 1.0f, sliderPos, 2.0f, bottom - sliderPos);

        g.setColour (SCol::text);
        g.fillRoundedRectangle (cx - 9.0f, sliderPos - 2.5f, 18.0f, 5.0f, 2.0f);
    }
    else
    {
        const float cy = (float) y + (float) height * 0.5f;
        const float left = (float) x + 6.0f;
        const float right = (float) x + (float) width - 6.0f;

        juce::ignoreUnused (minSliderPos, maxSliderPos);

        g.setColour (SCol::line);
        g.fillRect (left, cy - 1.0f, right - left, 2.0f);

        g.setColour (SCol::accent.withAlpha (0.75f));
        g.fillRect (left, cy - 1.0f, juce::jmax (0.0f, sliderPos - left), 2.0f);

        g.setColour (SCol::text);
        g.fillRoundedRectangle (sliderPos - 2.5f, cy - 9.0f, 5.0f, 18.0f, 2.0f);
    }
}

void SurfaceLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    juce::ignoreUnused (slider);

    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto lineWidth = juce::jmax (2.0f, radius * 0.14f);
    const auto arcRadius = radius - lineWidth * 0.5f - 1.0f;

    if (arcRadius <= 1.0f)
        return;

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                         rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (SCol::line);
    g.strokePath (track, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    juce::Path value;
    value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                         rotaryStartAngle, angle, true);
    g.setColour (SCol::accent);
    g.strokePath (value, juce::PathStrokeType (lineWidth, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const auto inner = arcRadius - lineWidth * 1.4f;
    juce::Path pointer;
    pointer.startNewSubPath (centre.x + std::sin (angle) * inner * 0.2f,
                             centre.y - std::cos (angle) * inner * 0.2f);
    pointer.lineTo (centre.x + std::sin (angle) * inner,
                    centre.y - std::cos (angle) * inner);
    g.setColour (SCol::text);
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (1.5f, lineWidth * 0.7f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void SurfaceLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                       int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);

    g.setColour (isButtonDown ? SCol::panel : SCol::panelAlt);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (box.hasKeyboardFocus (true) ? SCol::accentDim : SCol::line);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    juce::Path chevron;
    const auto cx = (float) width - 14.0f;
    const auto cy = (float) height * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
    chevron.lineTo (cx, cy + 2.0f);
    chevron.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (SCol::dim);
    g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void SurfaceLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (SCol::panelAlt);
    g.setColour (SCol::line);
    g.drawRect (0, 0, width, height, 1);
}

//==============================================================================
HeaderBar::HeaderBar()
{
    const juce::StringArray names { "Wiring", "Mix", "Visual", "Settings" };

    for (int i = 0; i < 4; ++i)
    {
        tabs[i].setButtonText (names[i]);
        tabs[i].setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        tabs[i].onClick = [this, i]
        {
            if (onTabSelected)
                onTabSelected (i);
        };
        addAndMakeVisible (tabs[i]);
    }

    auto findHost = [this]() -> WindowHost*
    {
        return dynamic_cast<WindowHost*> (getTopLevelComponent());
    };

    minimiseButton.onClick = [findHost] { if (auto* host = findHost()) host->minimiseWindow(); };
    maximiseButton.onClick = [findHost] { if (auto* host = findHost()) host->toggleMaximise(); };
    closeButton.onClick = [findHost] { if (auto* host = findHost()) host->closeWindow(); };

    minimiseButton.setTooltip ("Minimise");
    maximiseButton.setTooltip ("Maximise");
    closeButton.setTooltip ("Close");

    addAndMakeVisible (minimiseButton);
    addAndMakeVisible (maximiseButton);
    addAndMakeVisible (closeButton);

    setActiveTab (0);
}

void HeaderBar::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isLeftButtonDown())
        return;

    if (auto* top = getTopLevelComponent(); top != nullptr && top != this)
        dragger.startDraggingComponent (top, e);
}

void HeaderBar::mouseDrag (const juce::MouseEvent& e)
{
    if (auto* top = getTopLevelComponent(); top != nullptr && top != this)
        dragger.dragComponent (top, e, nullptr);
}

void HeaderBar::mouseDoubleClick (const juce::MouseEvent&)
{
    if (auto* host = dynamic_cast<WindowHost*> (getTopLevelComponent()))
        host->toggleMaximise();
}

void HeaderBar::setActiveTab (int index)
{
    activeTab = index;

    for (int i = 0; i < 4; ++i)
        tabs[i].setToggleState (i == index, juce::dontSendNotification);

    repaint();
}

void HeaderBar::setStatus (const juce::String& status)
{
    if (statusText == status)
        return;

    statusText = status;
    repaint();
}

void HeaderBar::paint (juce::Graphics& g)
{
    g.fillAll (SCol::panel);

    g.setColour (SCol::accent);
    g.fillRect (12.0f, (float) getHeight() * 0.5f - 5.0f, 9.0f, 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("SURFACE", 26, 0, 78, getHeight(), juce::Justification::centredLeft);

    g.setColour (SCol::dim);
    g.setFont (uiFont (10.5f));

    const int statusX = 420;
    const int statusW = juce::jmax (0, getWidth() - statusX - 146);

    if (statusW > 60)
        g.drawFittedText (statusText, statusX, 0, statusW, getHeight(),
                          juce::Justification::centredRight, 1);

    g.setColour (SCol::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

void HeaderBar::resized()
{
    const int tabHeight = 26;
    const int tabWidth = 76;
    int x = 112;

    for (auto& tab : tabs)
    {
        tab.setBounds (x, (getHeight() - tabHeight) / 2, tabWidth, tabHeight);
        x += tabWidth + 2;
    }

    int buttonX = getWidth() - 3 * 42 - 6;

    for (auto* button : { &minimiseButton, &maximiseButton, &closeButton })
    {
        button->setBounds (buttonX, (getHeight() - 28) / 2, 42, 28);
        buttonX += 42;
    }
}

//==============================================================================
GraphView::GraphView (Engine& e)
    : engine (e)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);

    addDevice.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    addDevice.setColour (juce::TextButton::textColourOffId, SCol::text);
    addDevice.onClick = [this]
    {
        if (onAddDevice)
            onAddDevice();
        else
            showAddMenu();
    };
    addAndMakeVisible (addDevice);

    scanButton.setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    scanButton.setColour (juce::TextButton::textColourOffId, SCol::dim);
    scanButton.onClick = [this]
    {
        scanButton.setEnabled (false);
        juce::Component::SafePointer<GraphView> safe (this);

        engine.scanPlugins ([safe]
        {
            if (safe != nullptr)
            {
                safe->scanButton.setEnabled (true);
                safe->repaint();
            }
        });
    };
    addAndMakeVisible (scanButton);
}

void GraphView::resized()
{
    addDevice.setBounds (getWidth() - 136, 10, 124, 26);
    scanButton.setBounds (getWidth() - 206, 10, 62, 26);
}

void GraphView::showAddMenu()
{
    showAddMenu ({});
}

void GraphView::showAddMenu (juce::Point<int> screenPosition)
{
    const auto types = engine.knownPlugins().getTypes();

    std::vector<int> order ((size_t) types.size());

    for (int i = 0; i < types.size(); ++i)
        order[(size_t) i] = i;

    std::sort (order.begin(), order.end(), [&types] (int a, int b)
    {
        return types[a].name.compareIgnoreCase (types[b].name) < 0;
    });

    juce::PopupMenu menu;
    menu.addSectionHeader (types.isEmpty() ? juce::String ("No devices found yet")
                                           : juce::String (types.size()) + " devices");

    if (types.size() > 14)
    {
        std::map<juce::String, juce::PopupMenu> groups;

        for (int index : order)
        {
            auto manufacturer = types[index].manufacturerName.trim();

            if (manufacturer.isEmpty())
                manufacturer = "Other";

            groups[manufacturer].addItem (index + 1, types[index].name);
        }

        for (auto& group : groups)
            menu.addSubMenu (group.first, group.second);
    }
    else
    {
        for (int index : order)
            menu.addItem (index + 1, types[index].name);
    }

    menu.addSeparator();
    menu.addItem (9001, "Scan for plugins...");

    juce::Component::SafePointer<GraphView> safe (this);

    auto options = juce::PopupMenu::Options();

    if (screenPosition.isOrigin())
        options = options.withTargetComponent (&addDevice);
    else
        options = options.withTargetScreenArea ({ screenPosition.x, screenPosition.y, 1, 1 });

    menu.showMenuAsync (options, [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 9001)
        {
            safe->engine.scanPlugins ([safe]
            {
                if (safe != nullptr)
                    safe->repaint();
            });
            return;
        }

        const auto list = safe->engine.knownPlugins().getTypes();
        const int index = result - 1;

        if (! juce::isPositiveAndBelow (index, list.size()))
            return;

        juce::String error;

        if (safe->engine.addPlugin (list[index], error) < 0)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Could not load device",
                                                    error.isNotEmpty() ? error
                                                                       : juce::String ("Unknown error"));
    });
}

void GraphView::showNodeMenu (int nodeId, juce::Point<int> screenPosition)
{
    auto* node = engine.findNode (nodeId);

    if (node == nullptr)
        return;

    bool hasCables = false;

    for (const auto& connection : engine.getConnections())
        if (connection.first == nodeId || connection.second == nodeId)
            hasCables = true;

    const bool editable = nodeId >= 2;

    juce::ignoreUnused (screenPosition);

    juce::PopupMenu menu;
    menu.addSectionHeader (node->getName());
    menu.addItem (1, "Open editor", editable);
    menu.addItem (2, engine.isNodeBypassed (nodeId) ? "Enable device" : "Bypass device",
                  editable, engine.isNodeBypassed (nodeId));
    menu.addItem (3, "Rename...");
    menu.addItem (6, "Duplicate device", editable);
    menu.addSeparator();
    menu.addItem (4, "Disconnect all cables", hasCables);
    menu.addItem (5, "Remove device", editable);

    juce::Component::SafePointer<GraphView> safe (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                        [safe, nodeId] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 1)
        {
            if (safe->onOpenEditor)
                safe->onOpenEditor (nodeId);
        }
        else if (result == 2)
        {
            safe->engine.setNodeBypassed (nodeId, ! safe->engine.isNodeBypassed (nodeId));
            safe->repaint();
        }
        else if (result == 3)
        {
            safe->renameNode (nodeId);
        }
        else if (result == 6)
        {
            safe->engine.duplicateNode (nodeId);
        }
        else if (result == 4)
        {
            const auto connections = safe->engine.getConnections();

            for (const auto& connection : connections)
                if (connection.first == nodeId || connection.second == nodeId)
                    safe->engine.disconnectNodes (connection.first, connection.second);

            safe->repaint();
        }
        else if (result == 5)
        {
            if (safe->onRemoveNode)
                safe->onRemoveNode (nodeId);
        }
    });
}

void GraphView::showCanvasMenu (juce::Point<int> screenPosition)
{
    juce::ignoreUnused (screenPosition);

    juce::PopupMenu menu;
    menu.addSectionHeader ("Canvas");
    menu.addItem (10, "Add device...");
    menu.addItem (11, "Scan for plugins...");
    menu.addItem (12, "Arrange nodes");
    menu.addSeparator();
    menu.addItem (13, "Audio and MIDI settings");

    juce::Component::SafePointer<GraphView> safe (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                        [safe, screenPosition] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 10)
        {
            if (safe->onAddDevice)
                safe->onAddDevice();
            else
                safe->showAddMenu (screenPosition);
        }
        else if (result == 11)
            safe->scanButton.onClick();
        else if (result == 12)
            safe->arrangeNodes();
        else if (result == 13 && safe->onRequestSettings)
            safe->onRequestSettings();
    });
}

void GraphView::renameNode (int nodeId)
{
    auto* node = engine.findNode (nodeId);

    if (node == nullptr)
        return;

    auto* window = new juce::AlertWindow ("Rename device", {},
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", node->getName());
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<GraphView> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe, window, nodeId] (int result)
        {
            if (safe != nullptr && result == 1)
                safe->engine.renameNode (nodeId, window->getTextEditorContents ("name"));
        }), true);
}

void GraphView::arrangeNodes()
{
    const auto nodes = engine.getNodes();
    int pluginIndex = 0;

    for (auto* node : nodes)
    {
        if (node->isInput())
            engine.setNodePosition (node->getId(), { 20, 60 });
        else if (node->isOutput())
            engine.setNodePosition (node->getId(), { juce::jmax (300, getWidth() - nodeWidth - 20), 60 });
        else
        {
            engine.setNodePosition (node->getId(), { 240 + (pluginIndex % 2) * (nodeWidth + 24),
                                                     60 + (pluginIndex / 2) * (nodeHeight + 28) });
            ++pluginIndex;
        }
    }

    repaint();
}

juce::Rectangle<int> GraphView::nodeBounds (int nodeId) const
{
    const auto position = engine.getNodePosition (nodeId);
    return { position.x, position.y, nodeWidth, nodeHeight };
}

juce::Point<int> GraphView::inputPort (int nodeId) const
{
    const auto bounds = nodeBounds (nodeId);
    return { bounds.getX(), bounds.getCentreY() };
}

juce::Point<int> GraphView::outputPort (int nodeId) const
{
    const auto bounds = nodeBounds (nodeId);
    return { bounds.getRight(), bounds.getCentreY() };
}

GraphView::Hit GraphView::hitTest (juce::Point<int> position) const
{
    const auto nodes = engine.getNodes();

    for (auto* node : nodes)
    {
        if (outputPort (node->getId()).getDistanceFrom (position) <= 12)
            return { node->getId(), 2 };
    }

    for (auto* node : nodes)
    {
        if (inputPort (node->getId()).getDistanceFrom (position) <= 12)
            return { node->getId(), 1 };
    }

    for (int i = (int) nodes.size(); --i >= 0;)
    {
        if (nodeBounds (nodes[(size_t) i]->getId()).contains (position))
            return { nodes[(size_t) i]->getId(), 0 };
    }

    return {};
}

void GraphView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::line.withAlpha (0.55f));
    for (int y = 12; y < getHeight(); y += 28)
        for (int x = 12; x < getWidth(); x += 28)
            g.fillRect (x, y, 1, 1);

    // cables
    for (const auto& connection : engine.getConnections())
    {
        const auto from = outputPort (connection.first).toFloat();
        const auto to = inputPort (connection.second).toFloat();
        const auto dx = juce::jmax (50.0f, std::abs (to.x - from.x) * 0.5f);

        juce::Path cable;
        cable.startNewSubPath (from);
        cable.cubicTo (from.x + dx, from.y, to.x - dx, to.y, to.x, to.y);

        g.setColour (SCol::accent.withAlpha (0.35f));
        g.strokePath (cable, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    }

    if (cableFrom >= 0)
    {
        const auto from = outputPort (cableFrom).toFloat();
        const auto to = cableEnd.toFloat();
        const auto dx = juce::jmax (50.0f, std::abs (to.x - from.x) * 0.5f);

        juce::Path cable;
        cable.startNewSubPath (from);
        cable.cubicTo (from.x + dx, from.y, to.x - dx, to.y, to.x, to.y);

        const float dashes[] { 5.0f, 5.0f };
        juce::Path dashed;
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, cable, dashes, 2);

        g.setColour (SCol::accent);
        g.strokePath (dashed, juce::PathStrokeType (1.5f));
    }

    for (auto* node : engine.getNodes())
        paintNode (g, *node, node->getId() == selectedNodeId);

    if (engine.getNodes().size() <= 2 && AppConfig::get().showCanvasTips)
    {
        g.setColour (SCol::dim);
        g.setFont (uiFont (12.0f));
        g.drawText ("Drag an output dot into another node's input dot. "
                    "Right-click for device and canvas menus. Double-click empty space to add.",
                    getLocalBounds().removeFromBottom (30).reduced (16, 0),
                    juce::Justification::centredLeft, true);
    }
}

void GraphView::paintNode (juce::Graphics& g, Node& node, bool selected)
{
    const auto bounds = nodeBounds (node.getId());
    const auto area = bounds.toFloat();
    const bool bypassed = node.bypassed.load();

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area, 7.0f);

    g.setColour (node.getColour().withAlpha (bypassed ? 0.07f : 0.18f));
    g.fillRoundedRectangle (area.withHeight (24.0f), 7.0f);

    g.setColour (selected ? SCol::accent : SCol::line);
    g.drawRoundedRectangle (area, 7.0f, selected ? 1.6f : 1.0f);

    g.setColour (bypassed ? SCol::dim : SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText (node.getName(), bounds.withTrimmedLeft (12).withTrimmedRight (40).withHeight (24),
                juce::Justification::centredLeft, true);

    juce::String subtitle;

    if (auto* pluginNode = dynamic_cast<PluginNode*> (&node))
        subtitle = pluginNode->getFormatName()
                       + (pluginNode->isInstrument() ? juce::String ("  instrument")
                                                     : juce::String ("  effect"));
    else if (node.isInput())
        subtitle = "audio in + midi";
    else
        subtitle = "audio out";

    if (bypassed)
        subtitle = "bypassed  ·  " + subtitle;

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (subtitle, bounds.withTrimmedLeft (12).withTrimmedRight (40)
                              .withTrimmedTop (26).withHeight (18),
                juce::Justification::centredLeft, true);

    // stereo meters, pre-fader
    const auto meterArea = juce::Rectangle<int> (bounds.getRight() - 30, bounds.getBottom() - 32, 18, 24);
    const auto peakL = juce::jlimit (0.0f, 1.0f, node.getPeak (0));
    const auto peakR = juce::jlimit (0.0f, 1.0f, node.getPeak (1));

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto peak = ch == 0 ? peakL : peakR;
        const auto bar = juce::Rectangle<int> (meterArea.getX() + ch * 8, meterArea.getY(), 5,
                                               meterArea.getHeight());
        g.setColour (SCol::line);
        g.fillRect (bar);
        g.setColour (peak > 0.9f ? SCol::warn : SCol::accent);
        const int h = (int) std::round ((float) bar.getHeight() * std::sqrt (peak));
        g.fillRect (bar.withTop (bar.getBottom() - h));
    }

    // ports
    for (int port = 1; port <= 2; ++port)
    {
        const auto point = (port == 1 ? inputPort (node.getId()) : outputPort (node.getId())).toFloat();
        juce::Rectangle<float> dot (point.x - 5.0f, point.y - 5.0f, 10.0f, 10.0f);
        g.setColour (SCol::bg);
        g.fillEllipse (dot);
        g.setColour (SCol::accent);
        g.drawEllipse (dot, 1.5f);
    }
}

void GraphView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();

    const auto hit = hitTest (e.getPosition());

    if (e.mods.isPopupMenu())
    {
        if (hit.node >= 0)
        {
            selectedNodeId = hit.node;
            engine.setSelectedNode (hit.node);
            repaint();
            showNodeMenu (hit.node, e.getScreenPosition());
        }
        else
        {
            showCanvasMenu (e.getScreenPosition());
        }

        return;
    }

    if (hit.port == 2)
    {
        cableFrom = hit.node;
        cableEnd = e.getPosition();
        repaint();
        return;
    }

    if (hit.port == 0 && hit.node >= 0)
    {
        selectedNodeId = hit.node;
        engine.setSelectedNode (hit.node);
        draggingNode = hit.node;
        dragOffset = e.getPosition() - engine.getNodePosition (hit.node);
        repaint();
        return;
    }

    selectedNodeId = -1;
    engine.setSelectedNode (0);
    repaint();
}

void GraphView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingNode >= 0)
    {
        auto position = e.getPosition() - dragOffset;
        position.x = juce::jmax (0, position.x);
        position.y = juce::jmax (0, position.y);
        engine.setNodePosition (draggingNode, position);
        repaint();
    }
    else if (cableFrom >= 0)
    {
        cableEnd = e.getPosition();
        repaint();
    }
}

void GraphView::mouseUp (const juce::MouseEvent& e)
{
    if (cableFrom >= 0)
    {
        const auto hit = hitTest (e.getPosition());

        if (hit.port == 1 && hit.node >= 0)
            engine.connectNodes (cableFrom, hit.node);

        cableFrom = -1;
        repaint();
    }

    draggingNode = -1;
}

void GraphView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());

    if (hit.node >= 2 && onOpenEditor)
        onOpenEditor (hit.node);
    else if (hit.node < 0)
        showAddMenu (e.getScreenPosition());
}

bool GraphView::keyPressed (const juce::KeyPress& key)
{
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        && selectedNodeId >= 2)
    {
        if (onRemoveNode)
            onRemoveNode (selectedNodeId);

        selectedNodeId = -1;
        return true;
    }

    if (selectedNodeId >= 0 && (key.getTextCharacter() == 'b' || key.getTextCharacter() == 'B'))
    {
        engine.setNodeBypassed (selectedNodeId, ! engine.isNodeBypassed (selectedNodeId));
        repaint();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        selectedNodeId = -1;
        cableFrom = -1;
        repaint();
        return true;
    }

    return false;
}

//==============================================================================
ChannelStrip::ChannelStrip (Engine& e, int id)
    : engine (e), nodeId (id)
{
    if (auto* node = engine.findNode (id))
    {
        name = node->getName();
        accent = node->getColour();
    }

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (0.0, 1.5, 0.001);
    fader.setValue (1.0, juce::dontSendNotification);
    fader.setColour (juce::Slider::thumbColourId, accent);

    if (auto* node = engine.findNode (id))
        fader.setValue (node->gain.load (std::memory_order_relaxed), juce::dontSendNotification);
    fader.onValueChange = [this]
    {
        if (auto* node = engine.findNode (nodeId))
            node->gain.store ((float) fader.getValue(), std::memory_order_relaxed);
    };
    addAndMakeVisible (fader);
}

void ChannelStrip::resized()
{
    fader.setBounds (getWidth() / 2, 30, getWidth() / 2 - 8, getHeight() - 46);
}

void ChannelStrip::refresh()
{
    meterL = engine.getMeter (nodeId, 0);
    meterR = engine.getMeter (nodeId, 1);
    repaint (6, 28, 34, getHeight() - 40);
}

void ChannelStrip::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area.toFloat(), 6.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (11.0f, true));
    g.drawText (name, area.withHeight (26).reduced (8, 0), juce::Justification::centred, true);

    const juce::Rectangle<int> meters (8, 30, 24, getHeight() - 48);

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto peak = juce::jlimit (0.0f, 1.0f, ch == 0 ? meterL : meterR);
        const juce::Rectangle<int> bar (meters.getX() + ch * 13, meters.getY(), 9, meters.getHeight());

        g.setColour (SCol::line.withAlpha (0.7f));
        g.fillRect (bar);

        g.setColour (peak > 0.9f ? SCol::warn : accent);
        const int h = (int) std::round ((float) bar.getHeight() * std::sqrt (peak));
        g.fillRect (bar.withTop (bar.getBottom() - h));
    }
}

//==============================================================================
MixView::MixView (Engine& e)
    : engine (e)
{
    setOpaque (true);
    rebuild();
    startTimerHz (30);
}

void MixView::rebuild()
{
    strips.clear();

    for (auto* node : engine.getNodes())
    {
        auto* strip = strips.add (new ChannelStrip (engine, node->getId()));
        addAndMakeVisible (strip);
    }

    resized();
    repaint();
}

void MixView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("MIX", 16, 6, 100, 18, juce::Justification::centredLeft);

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText ("meters are pre-fader · fader trims the node output",
                getLocalBounds().removeFromTop (30).removeFromRight (getWidth() - 70),
                juce::Justification::centredRight, true);
}

void MixView::resized()
{
    const int stripWidth = 96;
    const int gap = 8;
    int x = 16;

    for (auto* strip : strips)
    {
        strip->setBounds (x, 34, stripWidth, juce::jmax (160, getHeight() - 50));
        x += stripWidth + gap;
    }
}

void MixView::timerCallback()
{
    for (auto* strip : strips)
        strip->refresh();
}

//==============================================================================
PadButton::PadButton (juce::MidiKeyboardState& s, int midiNote)
    : state (s), note (midiNote)
{
    setMouseClickGrabsKeyboardFocus (false);
}

void PadButton::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (active ? SCol::accentDim : SCol::panelAlt);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (active ? SCol::accent : SCol::line);
    g.drawRoundedRectangle (area, 6.0f, 1.0f);

    g.setColour (active ? SCol::text : SCol::dim);
    g.setFont (uiFont (12.0f, true));
    g.drawText ("PAD " + juce::String (note - 35), getLocalBounds(), juce::Justification::centred);
}

void PadButton::mouseDown (const juce::MouseEvent&)
{
    active = true;
    state.noteOn (1, note, 0.85f);
    repaint();
}

void PadButton::mouseUp (const juce::MouseEvent&)
{
    active = false;
    state.noteOff (1, note, 0.0f);
    repaint();
}

//==============================================================================
VisualView::VisualView (Engine& e)
    : engine (e)
{
    setOpaque (true);

    hint.setFont (uiFont (12.0f));
    hint.setColour (juce::Label::textColourId, SCol::dim);
    hint.setText ("Select a device in Wiring to map its controls.", juce::dontSendNotification);
    addAndMakeVisible (hint);

    pitchLabel.setFont (uiFont (10.0f, true));
    pitchLabel.setColour (juce::Label::textColourId, SCol::dim);
    pitchLabel.setText ("PITCH", juce::dontSendNotification);
    addAndMakeVisible (pitchLabel);

    modLabel.setFont (uiFont (10.0f, true));
    modLabel.setColour (juce::Label::textColourId, SCol::dim);
    modLabel.setText ("MOD", juce::dontSendNotification);
    addAndMakeVisible (modLabel);

    pitch.setSliderStyle (juce::Slider::LinearHorizontal);
    pitch.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    pitch.setRange (0.0, 16383.0, 1.0);
    pitch.setValue (8192.0, juce::dontSendNotification);
    pitch.onValueChange = [this]
    {
        engine.sendMidiMessage (juce::MidiMessage::pitchWheel (1, (int) pitch.getValue()));
    };
    pitch.onDragEnd = [this]
    {
        // a pitch wheel is a spring: let go and it snaps back to centre
        pitch.setValue (8192.0, juce::sendNotificationSync);
    };
    addAndMakeVisible (pitch);

    mod.setSliderStyle (juce::Slider::LinearHorizontal);
    mod.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    mod.setRange (0.0, 127.0, 1.0);
    mod.setValue (0.0, juce::dontSendNotification);
    mod.onValueChange = [this]
    {
        engine.sendMidiMessage (juce::MidiMessage::controllerEvent (1, 1, (int) mod.getValue()));
    };
    addAndMakeVisible (mod);

    static const int padNotes[] { 36, 38, 42, 46 };

    for (int note : padNotes)
    {
        auto* pad = pads.add (new PadButton (engine.keyboardState(), note));
        addAndMakeVisible (pad);
    }

    keyboard = std::make_unique<juce::MidiKeyboardComponent> (engine.keyboardState(),
                                                              juce::MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setKeyWidth (16.0f);
    keyboard->setAvailableRange (36, 96);
    keyboard->setLowestVisibleKey (48);
    keyboard->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, SCol::panelAlt);
    keyboard->setColour (juce::MidiKeyboardComponent::blackNoteColourId, SCol::bg);
    keyboard->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, SCol::line);
    keyboard->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, SCol::accent);
    keyboard->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId,
                         SCol::accent.withAlpha (0.25f));
    keyboard->setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colours::transparentBlack);
    keyboard->setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (*keyboard);

    rebuildControls();
    startTimerHz (4);
}

VisualView::~VisualView() = default;

void VisualView::refresh()
{
    auto* node = engine.findNode (engine.getSelectedNode());
    auto* pluginNode = dynamic_cast<PluginNode*> (node);
    const int count = pluginNode != nullptr ? pluginNode->getNumParameters() : 0;

    if (pluginNode == nullptr)
    {
        hint.setText ("Select a device in Wiring to map its controls.", juce::dontSendNotification);
    }
    else
    {
        hint.setText (pluginNode->getName() + " · " + juce::String (count) + " mapped controls",
                      juce::dontSendNotification);
    }

    if (engine.getSelectedNode() != currentSelection || count != currentParamCount)
    {
        rebuildControls();
        resized();
        repaint();
    }
}

void VisualView::rebuildControls()
{
    faders.clear();
    faderLabels.clear();
    knobs.clear();
    knobLabels.clear();

    auto* pluginNode = dynamic_cast<PluginNode*> (engine.findNode (engine.getSelectedNode()));
    const int count = pluginNode != nullptr ? pluginNode->getNumParameters() : 0;

    currentSelection = engine.getSelectedNode();
    currentParamCount = count;

    for (int i = 0; i < 4; ++i)
    {
        auto* slider = faders.add (new juce::Slider());
        slider->setSliderStyle (juce::Slider::LinearVertical);
        slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider->setRange (0.0, 1.0, 0.001);
        slider->setEnabled (i < count);

        if (i < count && pluginNode != nullptr)
            slider->setValue (pluginNode->getParameterValue (i), juce::dontSendNotification);

        slider->onValueChange = [this, i, slider]
        {
            if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (currentSelection)))
                node->setParameterValue (i, (float) slider->getValue());
        };
        addAndMakeVisible (slider);

        auto* label = faderLabels.add (new juce::Label());
        label->setFont (uiFont (10.0f));
        label->setColour (juce::Label::textColourId, SCol::dim);
        label->setJustificationType (juce::Justification::centred);
        label->setText (pluginNode != nullptr && i < count
                            ? pluginNode->getParameterName (i)
                            : juce::String ("-"),
                        juce::dontSendNotification);
        addAndMakeVisible (label);
    }

    for (int i = 0; i < 4; ++i)
    {
        const int index = i + 4;
        auto* slider = knobs.add (new juce::Slider());
        slider->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider->setRange (0.0, 1.0, 0.001);
        slider->setEnabled (index < count);

        if (index < count && pluginNode != nullptr)
            slider->setValue (pluginNode->getParameterValue (index), juce::dontSendNotification);

        slider->onValueChange = [this, index, slider]
        {
            if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (currentSelection)))
                node->setParameterValue (index, (float) slider->getValue());
        };
        addAndMakeVisible (slider);

        auto* label = knobLabels.add (new juce::Label());
        label->setFont (uiFont (10.0f));
        label->setColour (juce::Label::textColourId, SCol::dim);
        label->setJustificationType (juce::Justification::centred);
        label->setText (pluginNode != nullptr && index < count
                            ? pluginNode->getParameterName (index)
                            : juce::String ("-"),
                        juce::dontSendNotification);
        addAndMakeVisible (label);
    }
}

void VisualView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    const auto keyboardTop = getHeight() - 124;

    auto left = juce::Rectangle<int> (12, 10, (int) ((float) getWidth() * 0.60f), keyboardTop - 20);

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (left.toFloat(), 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (left.toFloat().reduced (0.5f), 8.0f, 1.0f);

    g.setColour (SCol::dim);
    g.setFont (uiFont (10.0f, true));
    g.drawText ("MACROS", left.getX() + 16, left.getY() + 10, 160, 16,
                juce::Justification::centredLeft);

    auto right = juce::Rectangle<int> (left.getRight() + 12, 10,
                                       getWidth() - left.getRight() - 24, keyboardTop - 20);

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (right.toFloat(), 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (right.toFloat().reduced (0.5f), 8.0f, 1.0f);

    g.setColour (SCol::dim);
    g.setFont (uiFont (10.0f, true));
    g.drawText ("PERFORM", right.getX() + 16, right.getY() + 10, 160, 16,
                juce::Justification::centredLeft);
}

void VisualView::resized()
{
    const auto keyboardTop = getHeight() - 124;

    auto left = juce::Rectangle<int> (12, 10, (int) ((float) getWidth() * 0.60f), keyboardTop - 20);
    auto right = juce::Rectangle<int> (left.getRight() + 12, 10,
                                       getWidth() - left.getRight() - 24, keyboardTop - 20);

    hint.setBounds (left.getX() + 16, left.getY() + 26, left.getWidth() - 32, 16);

    const int step = juce::jmax (46, (left.getWidth() - 24) / 8);
    const int faderHeight = juce::jlimit (56, 150, left.getHeight() - 120);

    for (int i = 0; i < faders.size(); ++i)
    {
        const int centre = left.getX() + 12 + i * step + step / 2;
        faders[i]->setBounds (centre - 18, left.getY() + 56, 36, faderHeight);
        faderLabels[i]->setBounds (centre - 26, left.getY() + 58 + faderHeight, 52, 14);
    }

    for (int i = 0; i < knobs.size(); ++i)
    {
        const int centre = left.getX() + 12 + (i + 4) * step + step / 2;
        const int knobSize = juce::jlimit (40, 56, step - 6);
        knobs[i]->setBounds (centre - knobSize / 2, left.getY() + 66, knobSize, knobSize);
        knobLabels[i]->setBounds (centre - 30, left.getY() + 70 + knobSize, 60, 14);
    }

    const int padWidth = juce::jlimit (40, 92, (right.getWidth() - 40) / 4);
    const int padHeight = juce::jlimit (30, 56, padWidth * 3 / 5);

    for (int i = 0; i < pads.size(); ++i)
        pads[i]->setBounds (right.getX() + 16 + i * (padWidth + 8), right.getY() + 34,
                            padWidth, padHeight);

    const int performY = right.getY() + 34 + padHeight + 22;
    pitchLabel.setBounds (right.getX() + 16, performY, 120, 14);
    pitch.setBounds (right.getX() + 16, performY + 16, right.getWidth() - 32, 20);
    modLabel.setBounds (right.getX() + 16, performY + 44, 120, 14);
    mod.setBounds (right.getX() + 16, performY + 60, right.getWidth() - 32, 20);

    if (keyboard != nullptr)
        keyboard->setBounds (12, keyboardTop, getWidth() - 24, 112);
}

void VisualView::timerCallback()
{
    auto* pluginNode = dynamic_cast<PluginNode*> (engine.findNode (currentSelection));
    if (pluginNode == nullptr)
        return;

    for (int i = 0; i < faders.size(); ++i)
        if (faders[i]->isEnabled() && ! faders[i]->isMouseButtonDown())
            faders[i]->setValue (pluginNode->getParameterValue (i), juce::dontSendNotification);

    for (int i = 0; i < knobs.size(); ++i)
        if (knobs[i]->isEnabled() && ! knobs[i]->isMouseButtonDown())
            knobs[i]->setValue (pluginNode->getParameterValue (i + 4), juce::dontSendNotification);

    if (engine.getSelectedNode() != currentSelection)
        refresh();
}

//==============================================================================
DeviceBrowser::DeviceBrowser (Engine& e)
    : engine (e)
{
    setWantsKeyboardFocus (true);

    search.setFont (uiFont (14.0f));
    search.setTextToShowWhenEmpty ("Search devices by name or maker", SCol::dim);
    search.onTextChange = [this] { rebuild(); };
    search.onReturnKey = [this]
    {
        const int row = list.getSelectedRow();

        if (row >= 0 || ! filtered.empty())
            addRow (row >= 0 ? row : 0);
    };
    addAndMakeVisible (search);

    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, SCol::panel);
    list.setColour (juce::ListBox::outlineColourId, SCol::line);
    list.setColour (juce::ListBox::textColourId, SCol::text);
    addAndMakeVisible (list);

    scanButton.onClick = [this]
    {
        scanButton.setEnabled (false);
        juce::Component::SafePointer<DeviceBrowser> safe (this);

        engine.scanPlugins ([safe]
        {
            if (safe != nullptr)
            {
                safe->scanButton.setEnabled (true);
                safe->rebuild();
                safe->repaint();
            }
        });
    };
    addAndMakeVisible (scanButton);

    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
}

void DeviceBrowser::show()
{
    search.clear();
    rebuild();
    setVisible (true);
    toFront (true);
    search.grabKeyboardFocus();
}

void DeviceBrowser::rebuild()
{
    types = engine.knownPlugins().getTypes();
    filtered.clear();

    const auto query = search.getText().trim().toLowerCase();

    for (int i = 0; i < types.size(); ++i)
    {
        if (query.isNotEmpty()
            && ! types[i].name.toLowerCase().contains (query)
            && ! types[i].manufacturerName.toLowerCase().contains (query))
            continue;

        filtered.push_back (i);
    }

    list.updateContent();

    if (! filtered.empty())
        list.selectRow (0);

    repaint();
}

int DeviceBrowser::getNumRows()
{
    return (int) filtered.size();
}

void DeviceBrowser::paintListBoxItem (int rowNumber, juce::Graphics& g, int width, int height,
                                      bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow (rowNumber, (int) filtered.size()))
        return;

    const auto& description = types[filtered[(size_t) rowNumber]];

    g.fillAll (rowIsSelected ? SCol::accentDim : SCol::panel);

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f));
    g.drawText (description.name, 12, 0, width - 96, height, juce::Justification::centredLeft, true);

    g.setColour (SCol::dim);
    g.setFont (uiFont (10.0f, true));
    g.drawText (description.pluginFormatName, width - 76, 0, 64, height,
                juce::Justification::centredRight, true);
}

void DeviceBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    addRow (row);
}

void DeviceBrowser::returnKeyPressed (int lastRowSelected)
{
    addRow (lastRowSelected);
}

void DeviceBrowser::addRow (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) filtered.size()))
        return;

    juce::String error;

    if (engine.addPlugin (types[filtered[(size_t) row]], error) < 0)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "Could not load device",
                                                error.isNotEmpty() ? error
                                                                   : juce::String ("Unknown error"));
        return;
    }

    if (onClose)
        onClose();
}

void DeviceBrowser::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg.withAlpha (0.78f));

    const auto panel = panelBounds.toFloat();
    g.setColour (SCol::panelAlt);
    g.fillRoundedRectangle (panel, 10.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (panel.reduced (0.5f), 10.0f, 1.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (15.0f, true));
    g.drawText ("Add device", panelBounds.getX() + 18, panelBounds.getY() + 12,
                panelBounds.getWidth() - 36, 22, juce::Justification::centredLeft);

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (juce::String ((int) filtered.size()) + " of " + juce::String (types.size())
                    + " devices",
                panelBounds.getX() + 18, panelBounds.getY() + 34,
                panelBounds.getWidth() - 36, 16, juce::Justification::centredLeft);

    if (types.isEmpty())
    {
        g.setFont (uiFont (12.0f));
        g.drawText ("Nothing scanned yet. Press Scan to look for VST3 plugins.",
                    panelBounds.getX() + 20, panelBounds.getY() + 110,
                    panelBounds.getWidth() - 40, 30, juce::Justification::centred);
    }
}

void DeviceBrowser::resized()
{
    const int w = juce::jmin (520, juce::jmax (320, getWidth() - 40));
    const int h = juce::jmin (420, juce::jmax (260, getHeight() - 40));
    panelBounds = juce::Rectangle<int> ((getWidth() - w) / 2, (getHeight() - h) / 2, w, h);

    auto inner = panelBounds.reduced (18);
    inner.removeFromTop (44);

    search.setBounds (inner.removeFromTop (30));
    inner.removeFromTop (10);

    auto buttons = inner.removeFromBottom (34);
    scanButton.setBounds (buttons.removeFromLeft (88));
    buttons.removeFromLeft (8);
    closeButton.setBounds (buttons.removeFromRight (80));
    inner.removeFromBottom (10);

    list.setBounds (inner);
}

void DeviceBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! panelBounds.contains (e.getPosition()) && onClose)
        onClose();
}

bool DeviceBrowser::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (onClose)
            onClose();

        return true;
    }

    return false;
}

//==============================================================================
PluginWindow::PluginWindow (const juce::String& name, juce::AudioProcessorEditor* editor)
    : DocumentWindow (name, SCol::panel, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
{
    setUsingNativeTitleBar (true);
    setContentOwned (editor, true);
    setResizable (editor != nullptr && editor->isResizable(), false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

//==============================================================================
SettingsView::SettingsView (Engine& e)
    : engine (e),
      audio (e.deviceManager(), 0, 2, 0, 2, true, false, true, false)
{
    setOpaque (true);

    const juce::StringArray names { "Audio", "Plugins", "Appearance", "Session", "About" };

    for (int i = 0; i < 5; ++i)
    {
        nav[i].setButtonText (names[i]);
        nav[i].setClickingTogglesState (true);
        nav[i].setRadioGroupId (7001);
        nav[i].setColour (juce::TextButton::buttonOnColourId, SCol::accentDim);
        nav[i].onClick = [this, i] { showSection (i); };
        addAndMakeVisible (nav[i]);
    }

    addChildComponent (audio);

    audioHint.setFont (uiFont (10.5f));
    audioHint.setColour (juce::Label::textColourId, SCol::dim);
    audioHint.setText ("ASIO appears in the device type list once an ASIO driver such as Koord ASIO is installed.",
                       juce::dontSendNotification);
    addChildComponent (audioHint);

    pluginInfo.setFont (uiFont (12.0f));
    pluginInfo.setColour (juce::Label::textColourId, SCol::text);
    pluginInfo.setJustificationType (juce::Justification::topLeft);
    addChildComponent (pluginInfo);

    sessionInfo.setFont (uiFont (12.0f));
    sessionInfo.setColour (juce::Label::textColourId, SCol::text);
    addChildComponent (sessionInfo);

    versionInfo.setFont (uiFont (12.0f));
    versionInfo.setColour (juce::Label::textColourId, SCol::dim);
    versionInfo.setText ("Surface 0.1.0  ·  JUCE 8  ·  AGPLv3", juce::dontSendNotification);
    addChildComponent (versionInfo);

    for (auto* button : { &scan, &clearPlugins, &save, &saveAs, &load, &fresh,
                          &openDataFolder, &openLog })
        addChildComponent (*button);

    addChildComponent (scanAtLaunch);
    addChildComponent (canvasTips);
    addChildComponent (rememberWindow);
    addChildComponent (zoomBox);

    for (int i = 0; i < numAccentPresets; ++i)
    {
        auto& button = accentButtons[i];
        button.setButtonText (getAccentPreset (i).name);
        button.setColour (juce::TextButton::buttonColourId,
                          juce::Colour (getAccentPreset (i).accent).withAlpha (0.4f));
        button.onClick = [this, i]
        {
            AppConfig::get().accent = i;
            AppConfig::get().save();
            applyAppearance();
        };
        addChildComponent (button);
    }

    zoomBox.addItem ("85%", 1);
    zoomBox.addItem ("100%", 2);
    zoomBox.addItem ("115%", 3);
    zoomBox.addItem ("130%", 4);
    zoomBox.onChange = [this]
    {
        static const float zooms[] { 0.85f, 1.0f, 1.15f, 1.3f };
        const int index = juce::jlimit (0, 3, zoomBox.getSelectedId() - 1);
        AppConfig::get().zoom = zooms[index];
        AppConfig::get().save();

        if (auto* host = dynamic_cast<WindowHost*> (getTopLevelComponent()))
            host->setUiZoom (AppConfig::get().zoom);
    };
    addChildComponent (zoomBox);

    scanAtLaunch.setClickingTogglesState (true);
    scanAtLaunch.setToggleState (AppConfig::get().scanAtStartup, juce::dontSendNotification);
    scanAtLaunch.onClick = [this]
    {
        AppConfig::get().scanAtStartup = scanAtLaunch.getToggleState();
        AppConfig::get().save();
    };

    canvasTips.setClickingTogglesState (true);
    canvasTips.setToggleState (AppConfig::get().showCanvasTips, juce::dontSendNotification);
    canvasTips.onClick = [this]
    {
        AppConfig::get().showCanvasTips = canvasTips.getToggleState();
        AppConfig::get().save();

        if (auto* top = getTopLevelComponent())
            top->repaint();
    };

    rememberWindow.setClickingTogglesState (true);
    rememberWindow.setToggleState (AppConfig::get().rememberWindow, juce::dontSendNotification);
    rememberWindow.onClick = [this]
    {
        AppConfig::get().rememberWindow = rememberWindow.getToggleState();
        AppConfig::get().save();
    };

    scan.onClick = [this]
    {
        scan.setEnabled (false);
        juce::Component::SafePointer<SettingsView> safe (this);

        engine.scanPlugins ([safe]
        {
            if (safe != nullptr)
            {
                safe->scan.setEnabled (true);
                safe->refresh();
            }
        });
    };

    clearPlugins.onClick = [this]
    {
        engine.knownPlugins().clear();
        engine.saveKnownPlugins();
        refresh();
    };

    save.onClick = [this] { if (onSaveSession) onSaveSession (false); };
    saveAs.onClick = [this] { if (onSaveSession) onSaveSession (true); };
    load.onClick = [this] { if (onLoadSession) onLoadSession(); };
    fresh.onClick = [this] { if (onNewSession) onNewSession(); };

    openDataFolder.onClick = [this] { engine.getAppDir().revealToUser(); };
    openLog.onClick = [this] { engine.getLogFile().revealToUser(); };

    showSection (audioSection);
    refresh();
    startTimerHz (2);
}

void SettingsView::showSection (int index)
{
    section = juce::jlimit (0, 4, index);

    for (int i = 0; i < 5; ++i)
        nav[i].setToggleState (i == section, juce::dontSendNotification);

    audio.setVisible (section == audioSection);
    audioHint.setVisible (section == audioSection);

    for (auto* component : { (juce::Component*) &pluginInfo, &scan, &clearPlugins, &scanAtLaunch })
        component->setVisible (section == pluginsSection);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setVisible (section == appearanceSection);

    zoomBox.setVisible (section == appearanceSection);
    canvasTips.setVisible (section == appearanceSection);
    rememberWindow.setVisible (section == appearanceSection);

    sessionInfo.setVisible (section == sessionSection);

    for (auto* component : { (juce::Component*) &save, &saveAs, &load, &fresh })
        component->setVisible (section == sessionSection);

    versionInfo.setVisible (section == aboutSection);
    openDataFolder.setVisible (section == aboutSection);
    openLog.setVisible (section == aboutSection);

    refresh();
    resized();
    repaint();
}

void SettingsView::applyAppearance()
{
    applyAccent (AppConfig::get().accent);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setColour (juce::TextButton::buttonOnColourId,
                                     juce::Colour (getAccentPreset (i).accent));

    repaint();

    if (auto* top = getTopLevelComponent())
        top->repaint();
}

void SettingsView::setSessionFile (const juce::File& file)
{
    sessionFile = file;
    refresh();
}

void SettingsView::refresh()
{
    const int count = engine.getKnownPluginCount();

    pluginInfo.setText (juce::String (count) + " device" + (count == 1 ? "" : "s")
                            + " known. Scanning reads the standard VST3 folders and remembers the result.",
                        juce::dontSendNotification);

    sessionInfo.setText (sessionFile.existsAsFile()
                             ? "Open session: " + sessionFile.getFileName()
                             : "No session saved yet.",
                         juce::dontSendNotification);

    const auto currentZoom = AppConfig::get().zoom;
    const int zoomId = currentZoom <= 0.9f ? 1 : currentZoom <= 1.05f ? 2
                                      : currentZoom <= 1.2f ? 3 : 4;

    if (zoomBox.getSelectedId() != zoomId)
        zoomBox.setSelectedId (zoomId, juce::dontSendNotification);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setToggleState (i == AppConfig::get().accent, juce::dontSendNotification);

    canvasTips.setToggleState (AppConfig::get().showCanvasTips, juce::dontSendNotification);
    rememberWindow.setToggleState (AppConfig::get().rememberWindow, juce::dontSendNotification);
    scanAtLaunch.setToggleState (AppConfig::get().scanAtStartup, juce::dontSendNotification);
}

juce::Rectangle<int> SettingsView::contentArea() const
{
    return { 160, 12, juce::jmax (0, getWidth() - 174), juce::jmax (0, getHeight() - 24) };
}

void SettingsView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (10.0f, 10.0f, 136.0f, (float) getHeight() - 20.0f, 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (10.5f, 10.5f, 135.0f, (float) getHeight() - 21.0f, 8.0f, 1.0f);

    const auto area = contentArea();

    juce::String title;
    juce::String description;

    switch (section)
    {
        case audioSection:
            title = "Audio & MIDI";
            description = "Device type, interface, sample rate, buffer size and MIDI inputs.";
            break;
        case pluginsSection:
            title = "Plugins";
            description = "Scan for VST3 devices, clear the list, or scan automatically on launch.";
            break;
        case appearanceSection:
            title = "Appearance";
            description = "Accent colour, interface zoom and canvas hints.";
            break;
        case sessionSection:
            title = "Session";
            description = "Save and load the whole graph together with plugin states.";
            break;
        default:
            title = "About";
            description = "Surface is a live keyboard host built on JUCE.";
            break;
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (15.0f, true));
    g.drawText (title, area.getX(), area.getY(), area.getWidth(), 22,
                juce::Justification::centredLeft);

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (description, area.getX(), area.getY() + 24, area.getWidth(), 16,
                juce::Justification::centredLeft);

    if (section == appearanceSection)
    {
        g.setFont (uiFont (10.0f, true));
        g.drawText ("ACCENT", area.getX(), area.getY() + 56, 160, 14,
                    juce::Justification::centredLeft);
        g.drawText ("INTERFACE ZOOM", area.getX(), area.getY() + 116, 160, 14,
                    juce::Justification::centredLeft);
    }
    else if (section == sessionSection)
    {
        g.setFont (uiFont (10.0f, true));
        g.drawText ("CURRENT SESSION", area.getX(), area.getY() + 56, 200, 14,
                    juce::Justification::centredLeft);
    }
    else if (section == aboutSection)
    {
        g.setColour (SCol::dim);
        g.setFont (uiFont (11.0f));
        g.drawFittedText ("Surface 0.1.0  ·  JUCE 8  ·  AGPLv3\n"
                          "Pre-fader meters · fan-out graph · VST3 hosting · ASIO\n\n"
                          "SHORTCUTS\n"
                          "Ctrl+S save   Ctrl+Shift+S save as   Ctrl+O open   Ctrl+N new\n"
                          "Ctrl+D duplicate device   Delete remove   B bypass   Esc deselect\n"
                          "Right-click a device or the canvas for its menu\n"
                          "Double-click empty canvas to add a device\n\n"
                          "Log: " + engine.getLogFile().getFullPathName(),
                          area.getX(), area.getY() + 52, area.getWidth(), 200,
                          juce::Justification::topLeft, 12);
    }
}

void SettingsView::resized()
{
    auto navArea = juce::Rectangle<int> (18, 18, 120, getHeight() - 36);
    const int navHeight = juce::jlimit (26, 34, (navArea.getHeight() - 16) / 5);

    for (int i = 0; i < 5; ++i)
    {
        nav[i].setBounds (navArea.getX(), navArea.getY() + i * (navHeight + 4),
                          navArea.getWidth(), navHeight);
    }

    const auto area = contentArea();

    audio.setBounds (area.getX(), area.getY() + 52, area.getWidth(),
                     juce::jmax (120, area.getHeight() - 82));
    audioHint.setBounds (area.getX(), area.getBottom() - 20, area.getWidth(), 18);

    pluginInfo.setBounds (area.getX(), area.getY() + 52, area.getWidth(), 38);
    scan.setBounds (area.getX(), area.getY() + 102, 118, 28);
    clearPlugins.setBounds (area.getX() + 128, area.getY() + 102, 96, 28);
    scanAtLaunch.setBounds (area.getX(), area.getY() + 146, 320, 24);

    const int swatchWidth = juce::jlimit (58, 84, (area.getWidth() - 32) / numAccentPresets);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setBounds (area.getX() + i * (swatchWidth + 8), area.getY() + 74,
                                     swatchWidth, 30);

    zoomBox.setBounds (area.getX(), area.getY() + 134, 140, 26);
    canvasTips.setBounds (area.getX(), area.getY() + 176, 320, 24);
    rememberWindow.setBounds (area.getX(), area.getY() + 204, 340, 24);

    sessionInfo.setBounds (area.getX(), area.getY() + 74, area.getWidth(), 20);
    save.setBounds (area.getX(), area.getY() + 112, 84, 28);
    saveAs.setBounds (area.getX() + 92, area.getY() + 112, 104, 28);
    load.setBounds (area.getX() + 204, area.getY() + 112, 84, 28);
    fresh.setBounds (area.getX() + 296, area.getY() + 112, 120, 28);

    versionInfo.setBounds (area.getX(), area.getY() + 52, area.getWidth(), 18);
    openDataFolder.setBounds (area.getX(), area.getY() + 140, 132, 28);
    openLog.setBounds (area.getX() + 140, area.getY() + 140, 100, 28);
}

void SettingsView::timerCallback()
{
    refresh();
}

//==============================================================================
MainComponent::MainComponent (Engine& e)
    : engine (e)
{
    header.onTabSelected = [this] (int index) { setTab (index); };
    addAndMakeVisible (header);

    graphView = std::make_unique<GraphView> (engine);
    graphView->onOpenEditor = [this] (int nodeId) { openPluginEditor (nodeId); };
    graphView->onRemoveNode = [this] (int nodeId)
    {
        closePluginEditor (nodeId);
        engine.removeNode (nodeId);
    };
    graphView->onRequestSettings = [this] { setTab (3); };
    graphView->onAddDevice = [this] { openDeviceBrowser(); };
    addChildComponent (*graphView);

    mixView = std::make_unique<MixView> (engine);
    addChildComponent (*mixView);

    visualView = std::make_unique<VisualView> (engine);
    addChildComponent (*visualView);

    settingsView = std::make_unique<SettingsView> (engine);
    settingsView->onSaveSession = [this] (bool saveAs) { saveSession (saveAs); };
    settingsView->onLoadSession = [this] { loadSession(); };
    settingsView->onNewSession = [this] { newSession(); };
    addChildComponent (*settingsView);

    engine.onGraphChanged = [this] { refreshAll(); };

    setTab (0);
    setWantsKeyboardFocus (true);
    startTimerHz (4);
    timerCallback();
}

MainComponent::~MainComponent()
{
    engine.onGraphChanged = nullptr;
    pluginWindows.clear();
}

void MainComponent::setTab (int index)
{
    currentTab = juce::jlimit (0, 3, index);

    if (deviceBrowser != nullptr)
        deviceBrowser->setVisible (false);

    graphView->setVisible (currentTab == wiring);
    mixView->setVisible (currentTab == mix);
    visualView->setVisible (currentTab == visual);
    settingsView->setVisible (currentTab == settings);

    header.setActiveTab (currentTab);

    if (currentTab == mix)
        mixView->rebuild();

    if (currentTab == visual)
        visualView->refresh();

    if (currentTab == settings)
        settingsView->refresh();

    resized();
    grabKeyboardFocus();
}

void MainComponent::refreshAll()
{
    // drop editor windows whose plugin node no longer exists
    for (auto it = pluginWindows.begin(); it != pluginWindows.end();)
    {
        if (engine.findNode (it->first) == nullptr)
            it = pluginWindows.erase (it);
        else
            ++it;
    }

    graphView->repaint();
    mixView->rebuild();

    if (currentTab == visual)
        visualView->refresh();

    if (currentTab == settings)
        settingsView->refresh();
}

void MainComponent::openPluginEditor (int nodeId)
{
    if (pluginWindows.count (nodeId) > 0)
    {
        pluginWindows[nodeId]->toFront (true);
        return;
    }

    auto* node = engine.findNode (nodeId);
    auto* pluginNode = dynamic_cast<PluginNode*> (node);

    if (pluginNode == nullptr || pluginNode->getInstance() == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                "No editor", "This node has no plugin editor.");
        return;
    }

    auto* editor = pluginNode->getInstance()->createEditorIfNeeded();

    if (editor == nullptr)
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                "No editor",
                                                pluginNode->getName()
                                                    + " does not provide a custom editor.");
        return;
    }

    auto window = std::make_unique<PluginWindow> (pluginNode->getName(), editor);
    window->setVisible (true);
    pluginWindows[nodeId] = std::move (window);
}

void MainComponent::closePluginEditor (int nodeId)
{
    pluginWindows.erase (nodeId);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);
}

void MainComponent::resized()
{
    header.setBounds (0, 0, getWidth(), 56);

    const auto content = juce::Rectangle<int> (0, 56, getWidth(), getHeight() - 56);
    graphView->setBounds (content);
    mixView->setBounds (content);
    visualView->setBounds (content);
    settingsView->setBounds (content);

    if (deviceBrowser != nullptr)
        deviceBrowser->setBounds (content);
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();

    if (mods.isCommandDown())
    {
        const int code = key.getKeyCode();

        if (code == 'S' || code == 's')
        {
            saveSession (mods.isShiftDown());
            return true;
        }

        if (code == 'O' || code == 'o')
        {
            loadSession();
            return true;
        }

        if (code == 'N' || code == 'n')
        {
            newSession();
            return true;
        }

        if (code == 'D' || code == 'd')
        {
            engine.duplicateNode (engine.getSelectedNode());
            return true;
        }
    }

    if (currentTab == wiring)
        return graphView->keyPressed (key);

    return false;
}

void MainComponent::openDeviceBrowser()
{
    if (deviceBrowser == nullptr)
    {
        deviceBrowser = std::make_unique<DeviceBrowser> (engine);
        deviceBrowser->onClose = [this]
        {
            if (deviceBrowser != nullptr)
                deviceBrowser->setVisible (false);
        };
        addChildComponent (*deviceBrowser);
    }

    deviceBrowser->setBounds (getLocalBounds().withTrimmedTop (56));
    deviceBrowser->show();
}

void MainComponent::saveSession (bool saveAs)
{
    if (! saveAs && sessionFile != juce::File() && sessionFile.existsAsFile())
    {
        engine.saveSession (sessionFile);
        settingsView->setSessionFile (sessionFile);
        return;
    }

    const auto startFile = sessionFile != juce::File()
                               ? sessionFile
                               : engine.getAppDir().getChildFile ("Session.surface");

    auto chooser = std::make_shared<juce::FileChooser> ("Save session", startFile, "*.surface");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, chooser] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              if (! file.hasFileExtension ("surface"))
                                  file = file.withFileExtension ("surface");

                              sessionFile = file;
                              engine.saveSession (file);
                              settingsView->setSessionFile (file);
                          });
}

void MainComponent::loadSession()
{
    auto chooser = std::make_shared<juce::FileChooser> ("Load session", engine.getAppDir(),
                                                        "*.surface");

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [this, chooser] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              juce::String error;

                              if (! engine.loadSession (file, error))
                              {
                                  juce::AlertWindow::showMessageBoxAsync (
                                      juce::MessageBoxIconType::WarningIcon, "Load failed", error);
                                  return;
                              }

                              sessionFile = file;
                              settingsView->setSessionFile (file);
                              refreshAll();
                          });
}

void MainComponent::newSession()
{
    pluginWindows.clear();
    engine.newSession();
    sessionFile = juce::File();
    settingsView->setSessionFile (sessionFile);
    refreshAll();
    setTab (wiring);
}

void MainComponent::timerCallback()
{
    const auto status = engine.getAudioStatus() + "    "
                            + juce::String (engine.getKnownPluginCount()) + " devices";

    header.setStatus (status);
}

} // namespace surface
