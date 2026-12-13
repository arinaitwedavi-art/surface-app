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
SurfaceLookAndFeel::SurfaceLookAndFeel()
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

    setActiveTab (0);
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
    g.fillRect (16.0f, (float) getHeight() * 0.5f - 5.0f, 9.0f, 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (15.0f, true));
    g.drawText ("SURFACE", 32, 0, 90, getHeight(), juce::Justification::centredLeft);

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));

    const int statusX = 480;
    const int statusW = juce::jmax (0, getWidth() - statusX - 16);
    g.drawText (statusText, statusX, 0, statusW, getHeight(),
                juce::Justification::centredRight, true);

    g.setColour (SCol::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

void HeaderBar::resized()
{
    const int tabHeight = 28;
    const int tabWidth = 84;
    int x = 128;

    for (auto& tab : tabs)
    {
        tab.setBounds (x, (getHeight() - tabHeight) / 2, tabWidth, tabHeight);
        x += tabWidth;
    }

    juce::ignoreUnused (activeTab);
}

//==============================================================================
GraphView::GraphView (Engine& e)
    : engine (e)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);

    addDevice.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    addDevice.setColour (juce::TextButton::textColourOffId, SCol::text);
    addDevice.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (addDevice);
}

void GraphView::resized()
{
    addDevice.setBounds (getWidth() - 136, 12, 124, 26);
}

void GraphView::showAddMenu()
{
    const auto types = engine.knownPlugins().getTypes();

    juce::PopupMenu menu;
    menu.addSectionHeader ("Add a device");

    for (int i = 0; i < types.size(); ++i)
        menu.addItem (i + 1, types[i].name + "   (" + types[i].pluginFormatName + ")");

    if (types.isEmpty())
        menu.addItem (9000, "No devices yet - scan first", false);

    menu.addSeparator();
    menu.addItem (9001, "Scan for plugins...");

    juce::Component::SafePointer<GraphView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addDevice),
                        [safe] (int result)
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

void GraphView::showNodeMenu (int nodeId)
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Device");
    menu.addItem (1, "Open editor");
    menu.addItem (2, "Disconnect all cables");
    menu.addItem (3, "Remove device");

    juce::Component::SafePointer<GraphView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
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
            const auto connections = safe->engine.getConnections();

            for (const auto& connection : connections)
                if (connection.first == nodeId || connection.second == nodeId)
                    safe->engine.disconnectNodes (connection.first, connection.second);

            safe->repaint();
        }
        else if (result == 3)
        {
            if (safe->onRemoveNode)
                safe->onRemoveNode (nodeId);
        }
    });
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

    if (engine.getNodes().size() <= 2)
    {
        g.setColour (SCol::dim);
        g.setFont (uiFont (13.0f));
        g.drawText ("Drag an output dot into another node's input dot. Right-click a node for options. "
                    "Use + Device to add a plugin.",
                    getLocalBounds().removeFromBottom (36).reduced (16, 0),
                    juce::Justification::centredLeft, true);
    }
}

void GraphView::paintNode (juce::Graphics& g, Node& node, bool selected)
{
    const auto bounds = nodeBounds (node.getId());
    const auto area = bounds.toFloat();

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area, 7.0f);

    g.setColour (node.getColour().withAlpha (0.18f));
    g.fillRoundedRectangle (area.withHeight (24.0f), 7.0f);

    g.setColour (selected ? SCol::accent : SCol::line);
    g.drawRoundedRectangle (area, 7.0f, selected ? 1.6f : 1.0f);

    g.setColour (SCol::text);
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
        if (hit.port == 0 && hit.node >= 0)
        {
            selectedNodeId = hit.node;
            engine.setSelectedNode (hit.node);
            repaint();
            showNodeMenu (hit.node);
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

    if (hit.port == 0 && hit.node >= 2 && onOpenEditor)
        onOpenEditor (hit.node);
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

    audioTitle.setFont (uiFont (10.0f, true));
    audioTitle.setColour (juce::Label::textColourId, SCol::dim);
    audioTitle.setText ("AUDIO & MIDI", juce::dontSendNotification);
    addAndMakeVisible (audioTitle);

    addAndMakeVisible (audio);

    pluginTitle.setFont (uiFont (10.0f, true));
    pluginTitle.setColour (juce::Label::textColourId, SCol::dim);
    pluginTitle.setText ("DEVICES", juce::dontSendNotification);
    addAndMakeVisible (pluginTitle);

    pluginInfo.setFont (uiFont (12.0f));
    pluginInfo.setColour (juce::Label::textColourId, SCol::dim);
    addAndMakeVisible (pluginInfo);

    sessionTitle.setFont (uiFont (10.0f, true));
    sessionTitle.setColour (juce::Label::textColourId, SCol::dim);
    sessionTitle.setText ("SESSION", juce::dontSendNotification);
    addAndMakeVisible (sessionTitle);

    for (auto* button : { &scan, &save, &load, &fresh, &openLog })
        addAndMakeVisible (*button);

    scan.onClick = [this]
    {
        juce::Component::SafePointer<SettingsView> safe (this);
        engine.scanPlugins ([safe]
        {
            if (safe != nullptr)
                safe->refresh();
        });
    };

    save.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save session",
                                                       engine.getAppDir().getChildFile ("Session.surface"),
                                                       "*.surface");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file != juce::File())
                                  {
                                      if (! file.hasFileExtension ("surface"))
                                          file = file.withFileExtension ("surface");

                                      engine.saveSession (file);
                                  }
                              });
    };

    load.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load session",
                                                       engine.getAppDir(),
                                                       "*.surface");
        chooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto file = fc.getResult();
                                  if (file == juce::File())
                                      return;

                                  juce::String error;
                                  if (! engine.loadSession (file, error))
                                      juce::AlertWindow::showMessageBoxAsync (
                                          juce::MessageBoxIconType::WarningIcon, "Load failed", error);
                              });
    };

    fresh.onClick = [this] { engine.newSession(); refresh(); };
    openLog.onClick = [this] { engine.getAppDir().revealToUser(); };

    about.setFont (uiFont (11.0f));
    about.setColour (juce::Label::textColourId, SCol::dim);
    about.setText ("Surface 0.1  ·  JUCE 8  ·  AGPLv3  ·  pre-fader meters, fan-out graph, VST3 hosting",
                   juce::dontSendNotification);
    addAndMakeVisible (about);

    logPath.setFont (uiFont (10.0f));
    logPath.setColour (juce::Label::textColourId, SCol::dim);
    logPath.setText (engine.getLogFile().getFullPathName(), juce::dontSendNotification);
    addAndMakeVisible (logPath);

    refresh();
    startTimerHz (2);
}

void SettingsView::refresh()
{
    const int count = engine.getKnownPluginCount();
    pluginInfo.setText (juce::String (count) + " device" + (count == 1 ? "" : "s")
                            + " known  ·  scan adds VST3 plugins from the default folders",
                        juce::dontSendNotification);
}

namespace
{
int settingsAudioHeight (int viewHeight)
{
    return juce::jlimit (110, 190, viewHeight - 230);
}
} // namespace

void SettingsView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    const int width = juce::jmin (620, getWidth() - 32);

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (16.0f, 10.0f, (float) width,
                            (float) juce::jmax (0, getHeight() - 20), 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (16.5f, 10.5f, (float) juce::jmax (0, width - 1),
                            (float) juce::jmax (0, getHeight() - 21), 8.0f, 1.0f);

    const int separatorY = 44 + settingsAudioHeight (getHeight()) + 6;
    g.setColour (SCol::line);
    g.fillRect (32, separatorY, juce::jmax (0, width - 32), 1);
}

void SettingsView::resized()
{
    const int width = juce::jmin (620, getWidth() - 32);
    int y = 24;

    audioTitle.setBounds (32, y, width - 32, 16);
    y += 20;

    const int audioHeight = settingsAudioHeight (getHeight());
    audio.setBounds (32, y, width - 64, audioHeight);
    y += audioHeight + 14;

    pluginTitle.setBounds (32, y, width - 32, 16);
    y += 20;
    pluginInfo.setBounds (32, y, width - 64, 18);
    y += 24;

    scan.setBounds (32, y, 96, 24);
    save.setBounds (136, y, 96, 24);
    load.setBounds (240, y, 96, 24);
    fresh.setBounds (344, y, 96, 24);
    y += 32;

    sessionTitle.setBounds (32, y, width - 32, 16);
    y += 20;
    openLog.setBounds (32, y, 120, 24);
    y += 32;

    about.setBounds (32, y, width - 64, 18);
    y += 20;
    logPath.setBounds (32, y, width - 64, 16);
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
    addChildComponent (*graphView);

    mixView = std::make_unique<MixView> (engine);
    addChildComponent (*mixView);

    visualView = std::make_unique<VisualView> (engine);
    addChildComponent (*visualView);

    settingsView = std::make_unique<SettingsView> (engine);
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
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (currentTab == wiring)
        return graphView->keyPressed (key);

    return false;
}

void MainComponent::timerCallback()
{
    const auto status = engine.getAudioStatus() + "    "
                            + juce::String (engine.getKnownPluginCount()) + " devices";

    static bool loggedOnce = false;
    if (! loggedOnce)
    {
        loggedOnce = true;
        juce::Logger::writeToLog ("[surface] header status: " + status);
    }

    header.setStatus (status);
}

} // namespace surface
