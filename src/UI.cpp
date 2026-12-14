#include "UI.h"

#if SURFACE_HAS_LOGO
 #include <BinaryData.h>
#endif

#include <algorithm>
#include <cmath>

namespace surface
{

juce::Font uiFont (float size, bool bold)
{
    return juce::Font (juce::FontOptions ("Segoe UI", size * SCol::uiScale,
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

void applyTheme (bool lightMode)
{
    // density really changes the interface: fonts scale with it
    static const float densityScale[] { 0.92f, 1.0f, 1.10f };
    SCol::uiScale = densityScale[juce::jlimit (0, 2, AppConfig::get().density)];

    if (lightMode)
    {
        SCol::bg = juce::Colour (0xfff2f5f6);
        SCol::panel = juce::Colour (0xffffffff);
        SCol::panelAlt = juce::Colour (0xffe9edee);
        SCol::line = juce::Colour (0xffccd4d8);
        SCol::text = juce::Colour (0xff16202a);
        SCol::dim = juce::Colour (0xff5f6f78);
        SCol::warn = juce::Colour (0xffd24444);
    }
    else
    {
        SCol::bg = juce::Colour (0xff050709);
        SCol::panel = juce::Colour (0xff0b0f12);
        SCol::panelAlt = juce::Colour (0xff12181d);
        SCol::line = juce::Colour (0xff1a2228);
        SCol::text = juce::Colour (0xffe7edf0);
        SCol::dim = juce::Colour (0xff76838a);
        SCol::warn = juce::Colour (0xffef6b6b);
    }
}

namespace
{
void restyleChildren (juce::Component& root)
{
    for (auto* child : root.getChildren())
    {
        if (child == nullptr)
            continue;

        if (auto* label = dynamic_cast<juce::Label*> (child))
        {
            if (! child->getProperties().contains ("surfaceRole"))
                child->getProperties().set ("surfaceRole",
                                            label->findColour (juce::Label::textColourId)
                                                     .getPerceivedBrightness() > 0.55f
                                                ? "primary" : "secondary");

            const bool primary = child->getProperties()["surfaceRole"].toString() == "primary";
            label->setColour (juce::Label::textColourId, primary ? SCol::text : SCol::dim);
        }
        else if (auto* button = dynamic_cast<juce::Button*> (child))
        {
            if (! button->getProperties().contains ("keepColour"))
                button->setColour (juce::TextButton::buttonColourId, SCol::panelAlt);

            button->setColour (juce::TextButton::textColourOffId, SCol::text);
            button->setColour (juce::TextButton::textColourOnId, SCol::text);
            button->setColour (juce::ToggleButton::textColourId, SCol::text);
            button->setColour (juce::ToggleButton::tickColourId, SCol::accent);
        }
        else if (auto* box = dynamic_cast<juce::ComboBox*> (child))
        {
            box->setColour (juce::ComboBox::backgroundColourId, SCol::panelAlt);
            box->setColour (juce::ComboBox::outlineColourId, SCol::line);
            box->setColour (juce::ComboBox::textColourId, SCol::text);
            box->setColour (juce::ComboBox::arrowColourId, SCol::dim);
        }
        else if (auto* editor = dynamic_cast<juce::TextEditor*> (child))
        {
            editor->setColour (juce::TextEditor::backgroundColourId, SCol::panelAlt);
            editor->setColour (juce::TextEditor::textColourId, SCol::text);
            editor->setColour (juce::TextEditor::outlineColourId, SCol::line);
            editor->setColour (juce::TextEditor::focusedOutlineColourId, SCol::accent);
        }
        else if (auto* list = dynamic_cast<juce::ListBox*> (child))
        {
            list->setColour (juce::ListBox::backgroundColourId, SCol::panel);
            list->setColour (juce::ListBox::outlineColourId, SCol::line);
            list->setColour (juce::ListBox::textColourId, SCol::text);
        }
        else if (auto* keys = dynamic_cast<juce::MidiKeyboardComponent*> (child))
        {
            keys->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, SCol::panelAlt);
            keys->setColour (juce::MidiKeyboardComponent::blackNoteColourId, SCol::bg);
            keys->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, SCol::line);
        }
        else if (auto* slider = dynamic_cast<juce::Slider*> (child))
        {
            slider->setColour (juce::Slider::thumbColourId, SCol::accent);
            slider->setColour (juce::Slider::trackColourId, SCol::accentDim);
            slider->setColour (juce::Slider::backgroundColourId, SCol::line);
        }

        restyleChildren (*child);
    }
}
} // namespace

void restyleTree (juce::Component& root)
{
    restyleChildren (root);
    root.repaint();
}

void applyAccent (int index)
{
    const auto& preset = getAccentPreset (index);
    SCol::accent = juce::Colour (preset.accent);
    SCol::accentDim = juce::Colour (preset.dim);

    if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
    {
        look->refreshColours();
        juce::LookAndFeel::setDefaultLookAndFeel (look);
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

    zoom = (float) file.getDoubleValue ("uiZoom", 1.3);
    accent = file.getIntValue ("accent", 0);
    scanAtStartup = file.getBoolValue ("scanAtStartup", false);
    rememberWindow = file.getBoolValue ("rememberWindow", true);
    midiChannelFilter = file.getIntValue ("midiChannelFilter", 0);
    midiTranspose = file.getIntValue ("midiTranspose", 0);
    velocityCurve = file.getIntValue ("velocityCurve", 0);
    lightMode = file.getBoolValue ("lightMode", false);
    density = file.getIntValue ("density", 1);
    pluginWindowsOnTop = file.getBoolValue ("pluginOnTop", false);
    fitPluginWindows = file.getBoolValue ("fitPluginWindows", true);
    sensitivity = file.getIntValue ("sensitivity", 1);
    autoEnableMidiInputs = file.getBoolValue ("autoEnableMidiInputs", true);
    lastTab = file.getIntValue ("lastTab", 0);
    lastSessionFile = file.getValue ("lastSessionFile", {});
}

void AppConfig::save()
{
    juce::PropertiesFile file (settingsOptions());

    file.setValue ("uiZoom", (double) zoom);
    file.setValue ("accent", accent);
    file.setValue ("scanAtStartup", scanAtStartup);
    file.setValue ("rememberWindow", rememberWindow);
    file.setValue ("midiChannelFilter", midiChannelFilter);
    file.setValue ("midiTranspose", midiTranspose);
    file.setValue ("velocityCurve", velocityCurve);
    file.setValue ("lightMode", lightMode);
    file.setValue ("density", density);
    file.setValue ("pluginOnTop", pluginWindowsOnTop);
    file.setValue ("fitPluginWindows", fitPluginWindows);
    file.setValue ("sensitivity", sensitivity);
    file.setValue ("autoEnableMidiInputs", autoEnableMidiInputs);
    file.setValue ("lastTab", lastTab);
    file.setValue ("lastSessionFile", lastSessionFile);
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
    setColour (juce::TextButton::buttonOnColourId, SCol::accent);
    setColour (juce::TextButton::textColourOffId, SCol::text);
    setColour (juce::TextButton::textColourOnId, SCol::bg);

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

    // solid fills only, and always the button's own colour: PANIC stays red,
    // mute stays red, solo stays orange, everything else is panelAlt
    auto fill = backgroundColour;

    if (shouldDrawButtonAsHighlighted && ! on)
        fill = fill.brighter (0.12f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);
}

void SurfaceLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                         bool, bool)
{
    const bool on = button.getToggleState();
    const auto onColour = button.findColour (juce::TextButton::buttonOnColourId);

    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (on ? (onColour.getPerceivedBrightness() > 0.55f ? SCol::bg : juce::Colours::white)
                    : button.findColour (juce::TextButton::textColourOffId));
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
        // liquid tank: one solid block of colour rising to the value
        const float trackWidth = 20.0f;
        const auto track = juce::Rectangle<float> ((float) x + ((float) width - trackWidth) * 0.5f,
                                                   (float) y + 4.0f,
                                                   trackWidth, (float) height - 8.0f);

        g.setColour (SCol::panelAlt);
        g.fillRoundedRectangle (track, 7.0f);

        auto fill = track.withTop (juce::jlimit (track.getY(), track.getBottom(), sliderPos));

        if (fill.getHeight() > 1.0f)
        {
            g.setColour (slider.findColour (juce::Slider::thumbColourId));
            g.fillRoundedRectangle (fill, 7.0f);
        }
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
    const juce::StringArray names { "Wiring", "Mix", "Visual", "Metronome", "Settings" };

    for (int i = 0; i < 5; ++i)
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

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffdc2626));
    panicButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffb91c1c));
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    panicButton.getProperties().set ("keepColour", true);   // appearance changes must not grey it out
    panicButton.setTooltip ("Stop every sounding note now");
    panicButton.onClick = [this] { if (onPanic) onPanic(); };
    addAndMakeVisible (panicButton);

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

    for (int i = 0; i < 5; ++i)
        tabs[i].setToggleState (i == index, juce::dontSendNotification);

    indicatorTarget = (float) (tabs[0].getX() + index * (tabs[0].getWidth() + 2));
    startTimerHz (60);
    repaint();
}

void HeaderBar::timerCallback()
{
    // slide the underline towards the active tab
    indicatorX += (indicatorTarget - indicatorX) * 0.45f;

    if (std::abs (indicatorTarget - indicatorX) < 0.5f)
    {
        indicatorX = indicatorTarget;
        stopTimer();
    }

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

   #if SURFACE_HAS_LOGO
    static const juce::Image logo = juce::ImageFileFormat::loadFrom (BinaryData::ivoryhost_png,
                                                                      (size_t) BinaryData::ivoryhost_pngSize);

    if (logo.isValid())
    {
        // draw at the source resolution, never upscaled: a 32 px logo stays sharp
        const int size = juce::jmin (24, logo.getWidth());
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo, 14, (getHeight() - size) / 2, size, size,
                     0, 0, logo.getWidth(), logo.getHeight());
    }
    else
   #endif
    {
        g.setColour (SCol::accent);
        g.fillRect (12.0f, (float) getHeight() * 0.5f - 5.0f, 9.0f, 10.0f);
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("SURFACE", 46, 0, 96, getHeight(), juce::Justification::centredLeft);

    // the moving underline is the only decoration on the tab row
    g.setColour (SCol::accent);
    g.fillRoundedRectangle (indicatorX, (float) getHeight() - 5.0f,
                            (float) tabs[0].getWidth(), 2.5f, 1.2f);
}

void HeaderBar::resized()
{
    // left to right: logo and name | centred tabs | PANIC | window buttons.
    // The audio status is not drawn here any more: it lives in Settings, so the
    // header stays symmetrical at every width.
    const int tabHeight = 28;
    const int tabWidth = 84;
    const int count = (int) (sizeof (tabs) / sizeof (tabs[0]));
    const int totalWidth = count * tabWidth + (count - 1) * 2;

    const int panicWidth = 84;
    const int rightEdge = getWidth() - 3 * 42 - 6 - panicWidth - 16;
    const int leftEdge = 156;

    int x = juce::jmax (leftEdge, leftEdge + (rightEdge - leftEdge - totalWidth) / 2);

    for (auto& tab : tabs)
    {
        tab.setBounds (x, (getHeight() - tabHeight) / 2, tabWidth, tabHeight);
        x += tabWidth + 2;
    }

    indicatorTarget = (float) (tabs[0].getX() + activeTab * (tabWidth + 2));

    if (indicatorX <= 0.0f)
        indicatorX = indicatorTarget;

    panicButton.setBounds (x + 12, (getHeight() - 30) / 2, panicWidth, 30);

    int buttonX = getWidth() - 3 * 42 - 6;

    for (auto* button : { &minimiseButton, &maximiseButton, &closeButton })
    {
        // full header height so the exact top-right corner is clickable when maximised
        button->setBounds (buttonX, 0, 42, getHeight());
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

namespace
{
// node colour choices: one list for the menu and for applying a choice
const juce::Colour kNodePresets[6] { juce::Colour (0xff2dd4bf), juce::Colour (0xff60a5fa),
                                     juce::Colour (0xffa78bfa), juce::Colour (0xfffbbf24),
                                     juce::Colour (0xfff472b6), juce::Colour (0xff94a3b8) };
} // namespace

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
    menu.addItem (7, "Show controls on Visual", editable);

    juce::PopupMenu colours;
    const auto& presets = kNodePresets;

    for (int i = 0; i < 6; ++i)
        colours.addItem (20 + i, "Colour " + juce::String (i + 1), true,
                         node->getColour() == presets[i]);

    menu.addSubMenu ("Colour", colours);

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
        else if (result == 7)
        {
            if (safe->onShowControls)
                safe->onShowControls (nodeId);
        }
        else if (result >= 20 && result <= 25)
        {
            const auto& presets = kNodePresets;
            safe->engine.setNodeColour (nodeId, presets[result - 20]);
            safe->repaint();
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

    const auto midiInputs = juce::MidiInput::getAvailableDevices();
    juce::PopupMenu midiInMenu;

    for (int i = 0; i < midiInputs.size(); ++i)
        midiInMenu.addItem (100 + i, midiInputs[i].name);

    menu.addSubMenu ("Add MIDI in", midiInMenu, ! midiInputs.isEmpty());

    menu.addItem (14, "Add MIDI out node");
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
        else if (result == 14)
        {
            safe->engine.addMidiOutputNode();
            safe->repaint();
        }
        else if (result >= 100)
        {
            const auto devices = juce::MidiInput::getAvailableDevices();
            const int index = result - 100;

            if (juce::isPositiveAndBelow (index, devices.size()))
            {
                safe->engine.addMidiInputNode (devices[index].identifier, devices[index].name);
                safe->repaint();
            }
        }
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
}

void GraphView::paintNode (juce::Graphics& g, Node& node, bool selected)
{
    const auto bounds = nodeBounds (node.getId());
    const auto area = bounds.toFloat();
    const bool bypassed = node.bypassed.load();

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area, 7.0f);

    // accent lives inside the head, never on the border
    g.setColour (bypassed ? SCol::accent.withAlpha (0.05f)
                          : SCol::accent.withAlpha (selected ? 0.32f : 0.16f));
    g.fillRoundedRectangle (area.withHeight (24.0f), 7.0f);

    g.setColour (SCol::line);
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
        subtitle = "audio in, midi in";
    else if (node.isMidiInput())
        subtitle = "midi in";
    else if (node.isMidiOutput())
        subtitle = "midi out";
    else
        subtitle = "audio out";

    if (bypassed)
        subtitle = "bypassed  ·  " + subtitle;

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (subtitle, bounds.withTrimmedLeft (12).withTrimmedRight (40)
                              .withTrimmedTop (26).withHeight (18),
                juce::Justification::centredLeft, true);

    // stereo meters, pre-fader, large enough to read at a glance
    const auto meterArea = juce::Rectangle<int> (bounds.getRight() - 34, bounds.getBottom() - 38, 24, 32);
    const auto peakL = juce::jlimit (0.0f, 1.0f, node.getPeak (0));
    const auto peakR = juce::jlimit (0.0f, 1.0f, node.getPeak (1));

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto peak = ch == 0 ? peakL : peakR;
        const auto bar = juce::Rectangle<int> (meterArea.getX() + ch * 12, meterArea.getY(), 8,
                                               meterArea.getHeight());
        g.setColour (SCol::panelAlt);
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

        // keep the node inside the canvas
        position.x = juce::jmin (position.x, juce::jmax (0, getWidth() - nodeWidth));
        position.y = juce::jmin (position.y, juce::jmax (0, getHeight() - nodeHeight));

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
    if (isMaster())
    {
        name = "Master";
        accent = SCol::accent;
    }
    else if (auto* node = engine.findNode (id))
    {
        name = node->getName();
        accent = node->getColour();
    }

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (0.0, 1.5, 0.001);
    fader.setColour (juce::Slider::thumbColourId, accent);

    if (isMaster())
        fader.setValue (engine.getMasterGain(), juce::dontSendNotification);
    else
        fader.setValue (engine.getNodeGain (id), juce::dontSendNotification);

    fader.onValueChange = [this]
    {
        if (isMaster())
            engine.setMasterGain ((float) fader.getValue());
        else
            engine.setNodeGain (nodeId, (float) fader.getValue());
    };
    addAndMakeVisible (fader);

    muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe0483f));
    muteButton.setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    muteButton.setClickingTogglesState (true);
    muteButton.setTooltip ("Mute this device");
    muteButton.onClick = [this]
    {
        engine.setNodeMuted (nodeId, muteButton.getToggleState());
        repaint();
    };
    addChildComponent (muteButton);
    soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe08b2f));
    soloButton.setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    soloButton.setClickingTogglesState (true);
    soloButton.setTooltip ("Solo this device");
    soloButton.onClick = [this]
    {
        engine.setNodeSoloed (nodeId, soloButton.getToggleState());
        repaint();
    };
    addChildComponent (soloButton);

    if (! isMaster())
    {
        muteButton.setVisible (true);
        soloButton.setVisible (true);
    }
}

void ChannelStrip::resized()
{
    const int stripWidth = getWidth();
    const int faderLeft = juce::jmax (34, stripWidth / 2);
    const int buttonRow = 24;

    fader.setBounds (faderLeft, 30, juce::jmax (20, stripWidth - faderLeft - 8),
                     juce::jmax (40, getHeight() - 46 - buttonRow));

    const int buttonWidth = (stripWidth - 16) / 2;
    muteButton.setBounds (8, getHeight() - buttonRow - 4, buttonWidth - 2, buttonRow - 4);
    soloButton.setBounds (8 + buttonWidth + 2, getHeight() - buttonRow - 4,
                          buttonWidth - 2, buttonRow - 4);
}

void ChannelStrip::refresh()
{
    const auto readMeter = [this] (int channel) -> float
    {
        return isMaster() ? engine.getMasterPeak (channel) : engine.getMeter (nodeId, channel);
    };

    // meters fall away smoothly and hold their peak for a moment
    const auto rawL = readMeter (0);
    const auto rawR = readMeter (1);

    meterL = juce::jmax (rawL, meterL * 0.82f);
    meterR = juce::jmax (rawR, meterR * 0.82f);

    if (rawL > holdL || rawR > holdR)
    {
        holdL = juce::jmax (holdL, rawL);
        holdR = juce::jmax (holdR, rawR);
        holdFrames = 24;
    }
    else if (--holdFrames < 0)
    {
        holdL *= 0.9f;
        holdR *= 0.9f;
    }

    if (! isMaster())
    {
        if (auto* node = engine.findNode (nodeId))
        {
            if (muteButton.getToggleState() != node->muted.load (std::memory_order_relaxed))
                muteButton.setToggleState (node->muted.load (std::memory_order_relaxed),
                                           juce::dontSendNotification);

            if (soloButton.getToggleState() != node->soloed.load (std::memory_order_relaxed))
                soloButton.setToggleState (node->soloed.load (std::memory_order_relaxed),
                                           juce::dontSendNotification);
        }
    }

    repaint (6, 28, 34, getHeight() - 40);
}

void ChannelStrip::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();

    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area.toFloat(), 6.0f);
    g.setColour (isMaster() ? SCol::accentDim : SCol::line);
    g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (11.0f, true));
    g.drawText (name, area.withHeight (26).reduced (8, 0), juce::Justification::centred, true);

    const juce::Rectangle<int> meters (8, 30, 24, getHeight() - 48 - 24);

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto peak = juce::jlimit (0.0f, 1.0f, ch == 0 ? meterL : meterR);
        const juce::Rectangle<int> bar (meters.getX() + ch * 13, meters.getY(), 9, meters.getHeight());

        g.setColour (SCol::line.withAlpha (0.7f));
        g.fillRect (bar);

        g.setColour (peak > 0.9f ? SCol::warn : accent);
        const int h = (int) std::round ((float) bar.getHeight() * std::sqrt (peak));
        g.fillRect (bar.withTop (bar.getBottom() - h));

        // peak hold line, matched to the node meters in Wiring
        const int hold = (int) std::round ((float) bar.getHeight()
                                           * std::sqrt (juce::jlimit (0.0f, 1.0f,
                                                                      ch == 0 ? holdL : holdR)));

        if (hold > 0)
        {
            g.setColour (SCol::text.withAlpha (0.7f));
            g.fillRect (bar.getX(), bar.getBottom() - hold - 1, bar.getWidth(), 1);
        }
    }
}

void ChannelStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showStripMenu();
}

void ChannelStrip::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! isMaster())
        engine.setNodeGain (nodeId, 1.0f);
}

void ChannelStrip::showStripMenu()
{
    if (isMaster())
        return;

    juce::PopupMenu menu;
    menu.addSectionHeader (name);
    menu.addItem (1, "Rename...");
    menu.addItem (2, "Reset fader to 0 dB");

    static const juce::uint32 presets[6] { 0xff2dd4bf, 0xff60a5fa, 0xffa78bfa,
                                           0xfffbbf24, 0xfff472b6, 0xff94a3b8 };

    juce::PopupMenu colours;

    for (int i = 0; i < 6; ++i)
        colours.addItem (20 + i, "Colour " + juce::String (i + 1));

    menu.addSubMenu ("Colour", colours);

    juce::Component::SafePointer<ChannelStrip> safe (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                        [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 2)
        {
            safe->engine.setNodeGain (safe->nodeId, 1.0f);
            return;
        }

        if (result >= 20 && result <= 25)
        {
            safe->engine.setNodeColour (safe->nodeId, juce::Colour (presets[result - 20]));
            return;
        }

        if (result == 1)
        {
            auto* alert = new juce::AlertWindow ("Rename device", {}, juce::MessageBoxIconType::NoIcon);
            alert->addTextEditor ("name", safe->name, "Name");
            alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
            alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

            juce::Component::SafePointer<ChannelStrip> inner (safe);
            const int nodeId = safe->nodeId;

            alert->enterModalState (true, juce::ModalCallbackFunction::create (
                                        [inner, alert, nodeId] (int outcome)
            {
                if (outcome != 1 || inner == nullptr)
                    return;

                const auto newName = alert->getTextEditorContents ("name").trim();

                if (newName.isNotEmpty())
                    inner->engine.renameNode (nodeId, newName);
            }), true);
        }
    });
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

    auto* master = strips.add (new ChannelStrip (engine, -1));
    addAndMakeVisible (master);

    resized();
    repaint();
}

void MixView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("MIX", 16, 6, 100, 18, juce::Justification::centredLeft);
}

void MixView::resized()
{
    const int density = juce::jlimit (0, 2, AppConfig::get().density);
    const int stripWidth = 84 + density * 8;
    const int gap = 8;
    const int masterWidth = stripWidth + 8;
    int x = 16;

    const int stripHeight = juce::jmax (160, getHeight() - 50);

    const int masterX = juce::jmax (16 + 12, getWidth() - masterWidth - 16);

    for (int i = 0; i < strips.size(); ++i)
    {
        if (i == strips.size() - 1)
        {
            // master sits hard right, separated from the device strips
            strips[i]->setBounds (masterX, 34, masterWidth, stripHeight);
            continue;
        }

        strips[i]->setBounds (x, 34, stripWidth, stripHeight);
        x += stripWidth + gap;
    }
}

void MixView::timerCallback()
{
    if (! isVisible())
        return;

    for (auto* strip : strips)
        strip->refresh();
}

//==============================================================================
PartsView::PartsView (Engine& e)
    : engine (e)
{
    setOpaque (true);

    for (int i = 0; i < Engine::numParts; ++i)
    {
        auto* row = rows.add (new Row());
        row->index = i;

        row->channel.addItem ("Omni", 1);

        for (int channel = 1; channel <= 16; ++channel)
            row->channel.addItem (juce::String (channel), channel + 1);

        row->channel.onChange = [this, i]
        {
            if (auto* row = rows[i])
                engine.setPartChannel (i, row->channel.getSelectedId() - 1);
        };
        addAndMakeVisible (row->channel);

        row->device.onChange = [this, i]
        {
            if (auto* row = rows[i])
            {
                const int index = row->device.getSelectedId() - 2;
                engine.setPartNode (i, juce::isPositiveAndBelow (index, deviceIds.size())
                                           ? deviceIds[index] : -1);
            }
        };
        addAndMakeVisible (row->device);
    }

    rebuildCombos();
}

void PartsView::rebuildCombos()
{
    deviceIds.clear();
    deviceNames.clear();

    for (auto* node : engine.getNodes())
    {
        if (node->getId() < 2)
            continue;

        deviceIds.add (node->getId());
        deviceNames.add (node->getName());
    }

    for (int i = 0; i < rows.size(); ++i)
    {
        auto* row = rows[i];

        row->device.clear (juce::dontSendNotification);
        row->device.addItem ("No device", 1);

        for (int d = 0; d < deviceNames.size(); ++d)
            row->device.addItem (deviceNames[d], d + 2);

        const int assigned = deviceIds.indexOf (engine.getPartNode (i));
        row->device.setSelectedId (assigned >= 0 ? assigned + 2 : 1, juce::dontSendNotification);
        row->channel.setSelectedId (engine.getPartChannel (i) + 1, juce::dontSendNotification);
    }

    repaint();
}

void PartsView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    auto area = getLocalBounds().reduced (16, 4);
    area.removeFromTop (18);

    const int colGap = 24;
    const int colWidth = (area.getWidth() - colGap) / 2;
    const int rowHeight = juce::jlimit (24, 34, (area.getHeight() - 12) / 8);

    g.setFont (uiFont (9.5f, true));

    for (int col = 0; col < 2; ++col)
    {
        const int x = area.getX() + col * (colWidth + colGap);

        g.setColour (SCol::dim);
        g.drawText ("PART", x, area.getY() - 16, 32, 12, juce::Justification::centredLeft);
        g.drawText ("CHANNEL", x + 34, area.getY() - 16, 96, 12, juce::Justification::centredLeft);
        g.drawText ("DEVICE", x + 138, area.getY() - 16, 120, 12, juce::Justification::centredLeft);

        g.setColour (SCol::line);
        g.fillRect (x, area.getY() - 3, colWidth, 1);
    }

    for (int i = 0; i < rows.size(); ++i)
    {
        const int col = i / 8;
        const int rowIndex = i % 8;
        const int x = area.getX() + col * (colWidth + colGap);
        const int y = area.getY() + rowIndex * rowHeight;

        const int assigned = deviceIds.indexOf (engine.getPartNode (i));

        g.setColour (assigned >= 0 ? SCol::accent : SCol::dim);
        g.setFont (uiFont (11.0f, assigned >= 0));
        g.drawText (juce::String (i + 1).paddedLeft ('0', 2), x, y, 30, rowHeight - 4,
                    juce::Justification::centredLeft);
    }
}

void PartsView::resized()
{
    auto area = getLocalBounds().reduced (16, 4);
    area.removeFromTop (18);

    const int colGap = 24;
    const int colWidth = (area.getWidth() - colGap) / 2;
    const int rowHeight = juce::jlimit (24, 34, (area.getHeight() - 12) / 8);

    for (int i = 0; i < rows.size(); ++i)
    {
        auto* row = rows[i];
        const int col = i / 8;
        const int rowIndex = i % 8;
        const int x = area.getX() + col * (colWidth + colGap);
        const int y = area.getY() + rowIndex * rowHeight;

        row->channel.setBounds (x + 34, y, 98, rowHeight - 5);
        row->device.setBounds (x + 138, y, juce::jmax (90, colWidth - 142), rowHeight - 5);
    }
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
    setWantsKeyboardFocus (true);

    hint.setFont (uiFont (11.0f));
    hint.setColour (juce::Label::textColourId, SCol::dim);
    hint.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (hint);

    editButton.setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    editButton.setColour (juce::TextButton::textColourOffId, SCol::text);
    editButton.onClick = [this] { setEditMode (! editMode); };
    addAndMakeVisible (editButton);

    const juce::StringArray tabNames { "Widget", "Parameter", "MIDI", "Style" };

    for (int i = 0; i < 4; ++i)
    {
        tabButtons[i].setButtonText (tabNames[i]);
        tabButtons[i].setClickingTogglesState (true);
        tabButtons[i].setRadioGroupId (9101);
        tabButtons[i].setColour (juce::TextButton::buttonOnColourId, SCol::accentDim);
        tabButtons[i].onClick = [this, i]
        {
            selectedTab = i;
            updateInspector();
        };
        addChildComponent (tabButtons[i]);
    }

    addFaderButton.onClick = [this] { addWidget (Widget::Type::fader); };
    addKnobButton.onClick = [this] { addWidget (Widget::Type::knob); };
    addButtonButton.onClick = [this] { addWidget (Widget::Type::button); };
    addLabelButton.onClick = [this] { addWidget (Widget::Type::label); };
    deleteWidget.onClick = [this] { removeSelectedWidget(); };
    duplicateWidget.onClick = [this]
    {
        if (auto* source = findWidget (selectedWidget))
        {
            Widget copy = *source;
            copy.id = nextWidgetId++;
            copy.colour = (int) (copy.id % 10);
            copy.bounds.translate (18, 18);

            const int maxX = juce::jmax (0, canvasArea.getWidth() - copy.bounds.getWidth());
            const int maxY = juce::jmax (0, canvasArea.getHeight() - copy.bounds.getHeight());
            copy.bounds.setPosition (juce::jlimit (0, maxX, copy.bounds.getX()),
                                     juce::jlimit (0, maxY, copy.bounds.getY()));

            copy.label = source->label + " copy";
            widgets.push_back (copy);
            selectedWidget = copy.id;
            saveLayout();
            updateInspector();
            repaint();
        }
    };

    for (auto* button : { &addFaderButton, &addKnobButton, &addButtonButton, &addLabelButton,
                          &deleteWidget, &duplicateWidget })
    {
        button->setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
        addChildComponent (*button);
    }

    // item id = node id; 1 means "No device". Node ids start at 2, so they never clash.
    deviceBox.setColour (juce::ComboBox::backgroundColourId, SCol::panelAlt);
    deviceBox.onChange = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            const int id = deviceBox.getSelectedId();
            widget->nodeId = id >= 2 ? id : -1;
            widget->paramIndex = -1;
            saveLayout();
            updateInspector();
            repaint();
        }
    };
    addChildComponent (deviceBox);

    parameterBox.setColour (juce::ComboBox::backgroundColourId, SCol::panelAlt);
    parameterBox.onChange = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->paramIndex = parameterBox.getSelectedId() - 1;

            if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget->nodeId)))
                if (widget->label.startsWith ("Fader") || widget->label.startsWith ("Knob")
                    || widget->label.startsWith ("Button"))
                    widget->label = node->getParameterName (widget->paramIndex);

            saveLayout();
            refreshSelectionText();
            repaint();
        }
    };
    addChildComponent (parameterBox);

    paramLearn.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    paramLearn.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
            startParameterLearn (widget->id, widget->nodeId);
        else
            inspectorStatus.setText ("Select a widget first", juce::dontSendNotification);
    };
    addChildComponent (paramLearn);

    paramClear.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->paramIndex = -1;
            saveLayout();
            updateInspector();
            repaint();
        }
    };
    addChildComponent (paramClear);

    midiLearn.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    midiLearn.onClick = [this]
    {
        auto* widget = findWidget (selectedWidget);

        if (widget == nullptr)
        {
            inspectorStatus.setText ("Select a widget first", juce::dontSendNotification);
            return;
        }

        if (widget->nodeId < 0)
        {
            inspectorStatus.setText ("Pick a device in the Device box first", juce::dontSendNotification);
            return;
        }

        if (widget->paramIndex < 0)
        {
            inspectorStatus.setText ("Pick a parameter in the list first, then Learn", juce::dontSendNotification);
            return;
        }

        if (! engine.beginCcLearn (widget->nodeId, widget->paramIndex))
        {
            inspectorStatus.setText ("MIDI learn could not start for this device", juce::dontSendNotification);
            return;
        }

        learnTarget = widget->id;
        learnNodeId = widget->nodeId;
        quickLearning = false;
        learnStartedMs = juce::Time::getMillisecondCounterHiRes();
        inspectorStatus.setText ("Move a hardware knob, fader or button...", juce::dontSendNotification);
    };
    addChildComponent (midiLearn);

    midiClear.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->cc = -1;
            widget->channel = 1;

            if (widget->nodeId >= 0 && widget->paramIndex >= 0)
                engine.clearCcMapping (widget->nodeId, widget->paramIndex);

            saveLayout();
            updateInspector();
            repaint();
        }
    };
    addChildComponent (midiClear);

    quickLearn.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    quickLearn.onClick = [this]
    {
        auto* widget = findWidget (selectedWidget);

        if (widget == nullptr)
        {
            inspectorStatus.setText ("Select a widget first", juce::dontSendNotification);
            return;
        }

        // step 1: the plugin parameter. Step 2 (the CC) is armed by the timer once step 1 is known.
        if (startParameterLearn (widget->id, widget->nodeId))
        {
            quickLearning = true;
            inspectorStatus.setText ("Quick learn: move a plugin control in its window",
                                     juce::dontSendNotification);
        }
    };
    addChildComponent (quickLearn);

    showOnPhone.setClickingTogglesState (true);
    showOnPhone.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->showOnPhone = showOnPhone.getToggleState();
            saveLayout();
        }
    };
    addChildComponent (showOnPhone);

    labelEditor.setFont (uiFont (12.0f));
    labelEditor.setColour (juce::TextEditor::backgroundColourId, SCol::panelAlt);
    labelEditor.setColour (juce::TextEditor::outlineColourId, SCol::line);
    labelEditor.setColour (juce::TextEditor::textColourId, SCol::text);
    labelEditor.setTextToShowWhenEmpty ("Widget label", SCol::dim);
    addChildComponent (labelEditor);

    applyLabel.setColour (juce::TextButton::buttonColourId, SCol::accentDim);
    applyLabel.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->label = labelEditor.getText();
            saveLayout();
            refreshSelectionText();
            repaint();
        }
    };
    addChildComponent (applyLabel);

    labelEditor.onReturnKey = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->label = labelEditor.getText();
            saveLayout();
            refreshSelectionText();
            updateInspector();
            repaint();
        }
    };

    static const juce::uint32 palettes[10] { 0xff2dd4bf, 0xff60a5fa, 0xffa78bfa,
                                             0xfffbbf24, 0xfff472b6, 0xff94a3b8,
                                             0xff4ade80, 0xff22d3ee, 0xfffb923c,
                                             0xfff87171 };

    for (int i = 0; i < 10; ++i)
    {
        colourButtons[i].setButtonText (juce::String());
        colourButtons[i].setColour (juce::TextButton::buttonColourId, juce::Colour (palettes[i]));
        colourButtons[i].onClick = [this, i]
        {
            if (auto* widget = findWidget (selectedWidget))
            {
                widget->colour = i;
                saveLayout();
                repaint();
            }
        };
        addChildComponent (colourButtons[i]);
    }

    toggleMode.onClick = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            widget->toggle = toggleMode.getToggleState();
            saveLayout();
        }
    };
    addChildComponent (toggleMode);

    inspectorStatus.setFont (uiFont (11.0f));
    inspectorStatus.setColour (juce::Label::textColourId, SCol::dim);
    addChildComponent (inspectorStatus);

    pitchLabel.setFont (uiFont (10.0f, true));
    pitchLabel.setColour (juce::Label::textColourId, SCol::dim);
    pitchLabel.setText ("PITCH", juce::dontSendNotification);
    addAndMakeVisible (pitchLabel);

    modLabel.setFont (uiFont (10.0f, true));
    modLabel.setColour (juce::Label::textColourId, SCol::dim);
    modLabel.setText ("MOD", juce::dontSendNotification);
    addAndMakeVisible (modLabel);

    pitch.setSliderStyle (juce::Slider::LinearVertical);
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

    mod.setSliderStyle (juce::Slider::LinearVertical);
    mod.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    mod.setRange (0.0, 127.0, 1.0);
    mod.setValue (0.0, juce::dontSendNotification);
    mod.onValueChange = [this]
    {
        engine.sendMidiMessage (juce::MidiMessage::controllerEvent (1, 1, (int) mod.getValue()));
    };
    addAndMakeVisible (mod);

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

    auto shiftOctave = [this] (int delta)
    {
        octaveShift = juce::jlimit (-2, 3, octaveShift + delta);
        keyboard->setLowestVisibleKey (48 + octaveShift * 12);
        repaint();
    };

    for (auto* button : { &octaveDown, &octaveUp })
    {
        button->setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
        addAndMakeVisible (*button);
    }

    octaveDown.onClick = [shiftOctave] { shiftOctave (-1); };
    octaveUp.onClick = [shiftOctave] { shiftOctave (1); };

    layoutLoaded = loadLayout();

    updateInspector();
    startTimerHz (30);   // CC feedback and parameter sync
}

VisualView::~VisualView()
{
    saveLayout();
}

bool VisualView::loadLayout()
{
    const auto file = engine.getAppDir().getChildFile ("layout-v2.xml");

    if (! file.existsAsFile())
        return false;

    auto xml = juce::XmlDocument::parse (file);

    if (xml == nullptr)
        return false;

    // older files were written against a different canvas size, so start fresh
    if (xml->getIntAttribute ("version", 1) < 3)
        return false;

    widgets.clear();
    nextWidgetId = 1;

    for (auto* element : xml->getChildWithTagNameIterator ("Widget"))
    {
        Widget widget;
        widget.id = element->getIntAttribute ("id", nextWidgetId);
        // ids below 2 are the input/output nodes: saved by an older build that bound to them
        const int savedNode = element->getIntAttribute ("node", -1);
        widget.nodeId = savedNode >= 2 ? savedNode : -1;
        widget.paramIndex = element->getIntAttribute ("param", -1);
        widget.cc = element->getIntAttribute ("cc", -1);
        widget.channel = element->getIntAttribute ("channel", 1);
        widget.showOnPhone = element->getBoolAttribute ("phone", true);
        widget.colour = element->getIntAttribute ("colour", 0);
        widget.pairId = element->getIntAttribute ("pair", -1);
        widget.storedValue = (float) element->getDoubleAttribute ("stored", -1.0);
        widget.label = element->getStringAttribute ("label");
        widget.bounds = { element->getIntAttribute ("x"), element->getIntAttribute ("y"),
                          element->getIntAttribute ("w", 70), element->getIntAttribute ("h", 120) };

        // a widget saved on a bigger canvas must not land outside this one
        if (canvasArea.getWidth() > 100 && canvasArea.getHeight() > 100)
        {
            const int maxX = juce::jmax (0, canvasArea.getWidth() - widget.bounds.getWidth());
            const int maxY = juce::jmax (0, canvasArea.getHeight() - widget.bounds.getHeight());
            widget.bounds.setPosition (juce::jlimit (0, maxX, widget.bounds.getX()),
                                       juce::jlimit (0, maxY, widget.bounds.getY()));
        }

        const auto type = element->getStringAttribute ("type");
        widget.type = type == "knob" ? Widget::Type::knob
                    : type == "button" ? Widget::Type::button
                    : type == "label" ? Widget::Type::label
                                      : Widget::Type::fader;
        widget.toggle = type != "momentary";

        widgets.push_back (widget);
        nextWidgetId = juce::jmax (nextWidgetId, widget.id + 1);
    }

    std::sort (widgets.begin(), widgets.end(),
               [] (const Widget& a, const Widget& b) { return a.id < b.id; });

    layoutNeedsScaling = true;

    // a layout saved before per-widget colours existed would render one colour
    bool allSameColour = true;

    for (size_t i = 1; i < widgets.size(); ++i)
        if (widgets[i].colour != widgets[0].colour)
            allSameColour = false;

    if (allSameColour)
        for (size_t i = 0; i < widgets.size(); ++i)
            widgets[i].colour = (int) (i % 10);

    return ! widgets.empty();
}

void VisualView::saveLayout()
{
    if (! layoutLoaded)
        return;

    if (onLayoutChanged)
        onLayoutChanged();

    juce::XmlElement root ("VisualLayout");
    root.setAttribute ("version", 3);

    for (const auto& widget : widgets)
    {
        auto* element = root.createNewChildElement ("Widget");
        const auto type = widget.type == Widget::Type::knob ? "knob"
                        : widget.type == Widget::Type::button ? (widget.toggle ? "button" : "momentary")
                        : widget.type == Widget::Type::label ? "label"
                                                             : "fader";
        element->setAttribute ("id", widget.id);
        element->setAttribute ("type", type);
        element->setAttribute ("node", widget.nodeId);
        element->setAttribute ("param", widget.paramIndex);
        element->setAttribute ("cc", widget.cc);
        element->setAttribute ("channel", widget.channel);
        element->setAttribute ("phone", widget.showOnPhone);
        element->setAttribute ("colour", widget.colour);
        element->setAttribute ("pair", widget.pairId);
        element->setAttribute ("stored", (double) widget.storedValue);
        element->setAttribute ("label", widget.label);
        element->setAttribute ("x", widget.bounds.getX());
        element->setAttribute ("y", widget.bounds.getY());
        element->setAttribute ("w", widget.bounds.getWidth());
        element->setAttribute ("h", widget.bounds.getHeight());
    }

    root.writeTo (engine.getAppDir().getChildFile ("layout-v2.xml"));
}



void VisualView::makeDefaultWidgets()
{
    widgets.clear();
    nextWidgetId = 1;

    const int width = canvasArea.getWidth() > 100 ? canvasArea.getWidth() : 900;
    const int height = canvasArea.getHeight() > 80 ? canvasArea.getHeight() : 340;

    constexpr int count = 9;
    constexpr int margin = 16;
    constexpr int gap = 12;
    constexpr int top = 20;
    constexpr int buttonHeight = 34;

    const int faderWidth = juce::jlimit (40, 84, (width - 2 * margin - (count - 1) * gap) / count);
    const int faderHeight = juce::jlimit (140, 300, height - top - buttonHeight - 24);

    for (int i = 0; i < count; ++i)
    {
        const int x = margin + i * (faderWidth + gap);

        Widget fader;
        fader.id = nextWidgetId++;
        fader.type = Widget::Type::fader;
        fader.cc = 20 + i;
        fader.channel = 1;
        fader.colour = i % 10;
        fader.label = "Fader " + juce::String (i + 1);
        fader.bounds = { x, top, faderWidth, faderHeight };
        widgets.push_back (fader);
        const int faderId = fader.id;

        // the button sits directly under its fader
        Widget button;
        button.id = nextWidgetId++;
        button.type = Widget::Type::button;
        button.cc = 40 + i;
        button.channel = 1;
        button.colour = i % 10;
        button.label = "Mute " + juce::String (i + 1);
        button.pairId = faderId;   // pressing it silences the fader above
        button.bounds = { x, top + faderHeight + 14, faderWidth, buttonHeight };
        widgets.push_back (button);
    }
}

void VisualView::refresh()
{
    hint.setText ({}, juce::dontSendNotification);

    if (widgets.empty())
    {
        if (! loadLayout())
            makeDefaultWidgets();

        layoutLoaded = true;
    }

    refreshSelectionText();
    repaint();
}

void VisualView::bindToNode (int nodeId)
{
    auto* node = dynamic_cast<PluginNode*> (engine.findNode (nodeId));

    if (node == nullptr)
        return;

    engine.setSelectedNode (nodeId);

    // drop the previous device's widgets, keep plain labels
    widgets.erase (std::remove_if (widgets.begin(), widgets.end(),
                                   [] (const Widget& widget)
                                   { return widget.type != Widget::Type::label; }),
                   widgets.end());

    const int parameterCount = node->getParameterCount();

    struct Pick
    {
        int index = -1;
        Widget::Type type = Widget::Type::knob;
        juce::String label;
    };

    std::vector<Pick> picks;

    const auto wantsFader = [] (const juce::String& lower)
    {
        return lower.contains ("volume") || lower.contains ("level") || lower.contains ("gain");
    };

    const auto wantsButton = [] (const juce::String& lower)
    {
        return lower.contains ("mute") || lower.contains ("solo") || lower.contains ("bypass")
            || lower.contains ("scene") || lower.contains ("program") || lower.contains ("articulation")
            || lower.contains ("keyswitch") || lower.contains ("key switch")
            || lower.contains ("enable") || lower.contains ("on/off");
    };

    const auto wantsKnob = [] (const juce::String& lower)
    {
        return lower.contains ("release") || lower.contains ("reverb") || lower.contains ("decay")
            || lower.contains ("attack") || lower.contains ("sustain") || lower.contains ("rate")
            || lower.contains ("size") || lower.contains ("time") || lower.contains ("mix")
            || lower.contains ("amount") || lower.contains ("depth") || lower.contains ("feedback")
            || lower.contains ("cutoff") || lower.contains ("resonance") || lower.contains ("pan")
            || lower.contains ("tone") || lower.contains ("bright") || lower.contains ("wet")
            || lower.contains ("dry");
    };

    for (int i = 0; i < parameterCount; ++i)
    {
        const auto name = node->getParameterName (i);
        const auto lower = name.toLowerCase();

        if (name.isEmpty())
            continue;

        Pick pick;
        pick.index = i;
        pick.label = name;

        if (wantsFader (lower))
            pick.type = Widget::Type::fader;
        else if (wantsButton (lower))
            pick.type = Widget::Type::button;
        else if (wantsKnob (lower))
            pick.type = Widget::Type::knob;
        else
            continue;   // nothing we can usefully show

        picks.push_back (pick);
    }

    // a plugin whose parameters are all unnamed still deserves controls
    if (picks.empty())
    {
        for (int i = 0; i < juce::jmin (8, parameterCount); ++i)
        {
            const auto name = node->getParameterName (i);

            if (name.isEmpty())
                continue;

            picks.push_back ({ i, Widget::Type::knob, name });
        }
    }

    const int width = canvasArea.getWidth() > 100 ? canvasArea.getWidth() : 900;
    const int canvasHeight = canvasArea.getHeight() > 80 ? canvasArea.getHeight() : 340;

    const int faderWidth = juce::jlimit (46, 72, width / 14);
    const int faderGap = 10;
    const int knobSize = 64;
    const int faderHeight = juce::jlimit (140, 280, canvasHeight - 90);
    int x = 16;
    int y = 20;
    int inRow = 0;

    auto nextPosition = [&] (int itemWidth, int itemHeight, int perRow) -> juce::Rectangle<int>
    {
        if (inRow == perRow)
        {
            inRow = 0;
            x = 16;
            y += itemHeight + 26;
        }

        const juce::Rectangle<int> bounds (x, y, itemWidth, itemHeight);
        x += itemWidth + faderGap;
        ++inRow;
        return bounds;
    };

    for (const auto& pick : picks)
    {
        if (pick.type == Widget::Type::fader)
        {
            Widget widget;
            widget.id = nextWidgetId++;
            widget.type = Widget::Type::fader;
            widget.nodeId = nodeId;
            widget.paramIndex = pick.index;
            widget.label = pick.label;
            widget.colour = (int) (widget.id % 10);
            widget.bounds = nextPosition (faderWidth, faderHeight, juce::jmax (2, (width - 32) / (faderWidth + faderGap)));
            widgets.push_back (widget);
        }
    }

    inRow = 0;
    x = 16;
    y += faderHeight + 30;

    for (const auto& pick : picks)
    {
        if (pick.type != Widget::Type::knob)
            continue;

        Widget widget;
        widget.id = nextWidgetId++;
        widget.type = Widget::Type::knob;
        widget.nodeId = nodeId;
        widget.paramIndex = pick.index;
        widget.label = pick.label;
        widget.colour = (int) (widget.id % 10);
        widget.bounds = nextPosition (knobSize, knobSize + 20, juce::jmax (2, (width - 32) / (knobSize + faderGap)));
        widgets.push_back (widget);
    }

    inRow = 0;
    x = 16;
    y += 104;

    for (const auto& pick : picks)
    {
        if (pick.type != Widget::Type::button)
            continue;

        Widget widget;
        widget.id = nextWidgetId++;
        widget.type = Widget::Type::button;
        widget.nodeId = nodeId;
        widget.paramIndex = pick.index;
        widget.label = pick.label;
        widget.colour = (int) (widget.id % 10);
        widget.bounds = nextPosition (96, 34, juce::jmax (2, (width - 32) / 106));
        widgets.push_back (widget);
    }

    layoutLoaded = true;
    saveLayout();
    updateInspector();
    refresh();
}

void VisualView::resetWidgets()
{
    engine.getAppDir().getChildFile ("layout-v2.xml").deleteFile();

    widgets.clear();
    nextWidgetId = 1;
    selectedWidget = -1;
    layoutLoaded = true;
    makeDefaultWidgets();
    updateInspector();
    repaint();
}

void VisualView::setEditMode (bool shouldEdit)
{
    editMode = shouldEdit;
    animating = true;
    startTimerHz (60);
    editButton.setButtonText (editMode ? "Done" : "Edit");
    editButton.setColour (juce::TextButton::buttonColourId,
                          editMode ? SCol::accentDim : SCol::panelAlt);

    if (! editMode)
    {
        // leaving edit mode must not leave a learn armed
        engine.cancelCcLearn();
        engine.cancelParameterLearn();
        learnTarget = -1;
        quickLearning = false;
    }

    updateInspector();
    resized();
    refresh();
}

void VisualView::applyPairMute (Widget& button)
{
    auto* fader = findWidget (button.pairId);

    if (fader == nullptr)
        return;

    const int index = widgetIndex (button.pairId);

    if (index < 0)
        return;

    if (button.value > 0.5f)
    {
        // capture the position only on the transition from unmuted to muted
        if (button.storedValue < 0.0f)
            button.storedValue = fader->value;

        setWidgetValue (index, 0.0f);
    }
    else if (button.storedValue >= 0.0f)
    {
        setWidgetValue (index, button.storedValue);
        button.storedValue = -1.0f;   // ready for the next mute
    }

    saveLayout();
}

int VisualView::widgetIndex (int id) const
{
    for (size_t i = 0; i < widgets.size(); ++i)
        if (widgets[i].id == id)
            return (int) i;

    return -1;
}

void VisualView::updateInspector()
{
    const bool visible = editMode;

    for (int i = 0; i < 4; ++i)
    {
        tabButtons[i].setVisible (visible);
        tabButtons[i].setToggleState (i == selectedTab, juce::dontSendNotification);
    }

    const bool widgetTab = visible && selectedTab == 0;
    const bool parameterTab = visible && selectedTab == 1;
    const bool midiTab = visible && selectedTab == 2;
    const bool styleTab = visible && selectedTab == 3;

    for (auto* button : { &addFaderButton, &addKnobButton, &addButtonButton, &addLabelButton,
                          &deleteWidget, &duplicateWidget })
        button->setVisible (widgetTab);

    deviceBox.setVisible (parameterTab);
    parameterBox.setVisible (parameterTab);
    paramLearn.setVisible (parameterTab);
    paramClear.setVisible (parameterTab);

    midiLearn.setVisible (midiTab);
    midiClear.setVisible (midiTab);
    quickLearn.setVisible (midiTab);
    showOnPhone.setVisible (midiTab);

    labelEditor.setVisible (styleTab);
    applyLabel.setVisible (styleTab);
    toggleMode.setVisible (styleTab);

    for (auto& button : colourButtons)
        button.setVisible (styleTab);

    inspectorStatus.setVisible (visible && inspectorStatus.getText().isNotEmpty());

    rebuildDeviceList();
    rebuildParameterList();

    if (auto* widget = findWidget (selectedWidget))
    {
        showOnPhone.setToggleState (widget->showOnPhone, juce::dontSendNotification);
        toggleMode.setToggleState (widget->toggle, juce::dontSendNotification);
        labelEditor.setText (widget->label, juce::dontSendNotification);
    }

    refreshSelectionText();
    resized();
    repaint();
}

void VisualView::refreshSelectionText()
{
    if (auto* widget = findWidget (selectedWidget))
    {
        auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget->nodeId));
        const juce::String typeName = widget->type == Widget::Type::knob ? "Knob"
                            : widget->type == Widget::Type::button ? "Button"
                            : widget->type == Widget::Type::label ? "Label"
                                                                  : "Fader";
        juce::String info = typeName + " " + juce::String (selectedWidget);

        if (node != nullptr && widget->paramIndex >= 0)
            info += "  ->  " + node->getName() + " / " + node->getParameterName (widget->paramIndex);

        if (widget->cc >= 0)
            info += "  ·  CC " + juce::String (widget->cc) + " ch " + juce::String (widget->channel);

        hint.setText ({}, juce::dontSendNotification);
    }
    else
    {
        hint.setText ({}, juce::dontSendNotification);
    }
}

void VisualView::rebuildDeviceList()
{
    deviceBox.clear (juce::dontSendNotification);
    deviceBox.addItem ("No device", 1);

    for (auto* node : engine.getNodes())
    {
        if (node->getId() < 2 || dynamic_cast<PluginNode*> (node) == nullptr)
            continue;

        deviceBox.addItem (node->getName(), node->getId());
    }

    const auto* widget = findWidget (selectedWidget);
    const int selected = (widget != nullptr && widget->nodeId >= 2) ? widget->nodeId : 1;
    deviceBox.setSelectedId (selected, juce::dontSendNotification);
}

bool VisualView::startParameterLearn (int widgetId, int nodeId)
{
    auto* pluginNode = dynamic_cast<PluginNode*> (engine.findNode (nodeId));

    if (pluginNode == nullptr)
    {
        inspectorStatus.setText ("Pick a device in the Device box first", juce::dontSendNotification);
        return false;
    }

    // without a window the user cannot move anything, so learn would wait forever
    if (pluginNode->getInstance() == nullptr || ! pluginNode->getInstance()->hasEditor())
    {
        inspectorStatus.setText ("This plugin has no window to move. Choose its parameter in the list instead.",
                                 juce::dontSendNotification);
        return false;
    }

    if (! engine.beginParameterLearn (nodeId))
    {
        inspectorStatus.setText ("This device has no parameters to learn", juce::dontSendNotification);
        return false;
    }

    learnTarget = widgetId;
    learnNodeId = nodeId;
    quickLearning = false;
    learnStartedMs = juce::Time::getMillisecondCounterHiRes();
    inspectorStatus.setText ("Move a control in the plugin window...", juce::dontSendNotification);

    if (onOpenEditor)
        onOpenEditor (nodeId);

    return true;
}

void VisualView::rebuildParameterList()
{
    parameterBox.clear (juce::dontSendNotification);

    // only the widget's own device: no fallback to whatever node happens to be selected
    auto* widget = findWidget (selectedWidget);
    const int nodeId = widget != nullptr ? widget->nodeId : -1;
    auto* node = dynamic_cast<PluginNode*> (engine.findNode (nodeId));

    if (node == nullptr)
    {
        parameterBox.setEnabled (false);
        parameterBox.addItem ("Pick a device above", 1);
        return;
    }

    parameterBox.setEnabled (true);

    const int count = node->getParameterCount();   // no cap: a 1000-parameter plugin lists all of them

    for (int i = 0; i < count; ++i)
    {
        const auto name = node->getParameterName (i);
        parameterBox.addItem (name.isNotEmpty() ? name : "Parameter " + juce::String (i + 1), i + 1);
    }

    if (widget != nullptr && widget->paramIndex >= 0)
        parameterBox.setSelectedId (widget->paramIndex + 1, juce::dontSendNotification);
}

int VisualView::widgetAt (juce::Point<int> position) const
{
    for (int i = (int) widgets.size(); --i >= 0;)
        if (widgets[(size_t) i].bounds.contains (position))
            return widgets[(size_t) i].id;

    return -1;
}

VisualView::Widget* VisualView::findWidget (int id)
{
    for (auto& widget : widgets)
        if (widget.id == id)
            return &widget;

    return nullptr;
}

void VisualView::addWidget (Widget::Type type)
{
    Widget widget;
    widget.id = nextWidgetId++;
    widget.type = type;

    const int offset = (widget.id % 10) * 14;

    switch (type)
    {
        case Widget::Type::fader:
            widget.label = "Fader " + juce::String (widget.id);
            widget.bounds = { 24 + offset, 34 + offset, 58, 140 };
            break;
        case Widget::Type::knob:
            widget.label = "Knob " + juce::String (widget.id);
            widget.bounds = { 100 + offset, 44 + offset, 64, 76 };
            break;
        case Widget::Type::button:
            widget.label = "Button " + juce::String (widget.id);
            widget.bounds = { 190 + offset, 54 + offset, 72, 36 };
            break;
        case Widget::Type::label:
            widget.label = "Label";
            widget.bounds = { 280 + offset, 70 + offset, 110, 26 };
            break;
    }

    widgets.push_back (widget);
    selectedWidget = widget.id;
    layoutLoaded = true;
    saveLayout();
    updateInspector();
    repaint();
}

void VisualView::removeSelectedWidget()
{
    if (selectedWidget < 0)
        return;

    widgets.erase (std::remove_if (widgets.begin(), widgets.end(),
                                   [this] (const Widget& widget)
                                   { return widget.id == selectedWidget; }),
                   widgets.end());

    selectedWidget = -1;
    saveLayout();
    updateInspector();
    repaint();
}

juce::String VisualView::buildAndroidLayout (int revision) const
{
    static const juce::uint32 palette[10] { 0xff2dd4bf, 0xff60a5fa, 0xffa78bfa,
                                            0xfffbbf24, 0xfff472b6, 0xff94a3b8,
                                            0xff4ade80, 0xff22d3ee, 0xfffb923c,
                                            0xfff87171 };

    juce::Array<juce::var> items;
    int order = 0;

    for (const auto& widget : widgets)
    {
        if (! widget.showOnPhone || widget.type == Widget::Type::label)
            continue;

        auto* entry = new juce::DynamicObject();
        entry->setProperty ("id", "w" + juce::String (widget.id));
        entry->setProperty ("kind", widget.type == Widget::Type::knob ? "knob"
                                : widget.type == Widget::Type::button ? "button" : "fader");
        entry->setProperty ("label", widget.label);
        entry->setProperty ("ch", juce::jlimit (1, 16, widget.channel));

        // no CC means "no CC": omit the field instead of advertising CC 0
        if (widget.cc >= 0)
            entry->setProperty ("cc", juce::jlimit (0, 127, widget.cc));

        entry->setProperty ("v", (double) juce::jlimit (0.0f, 1.0f, widget.value));

        const auto rgb = juce::String::toHexString ((int) (palette[(size_t) juce::jlimit (0, 9, widget.colour)] & 0xffffff))
                             .paddedLeft ('0', 6);
        entry->setProperty ("color", "#" + rgb);
        entry->setProperty ("order", order++);
        entry->setProperty ("showOnPhone", true);
        items.add (juce::var (entry));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("type", "layout");
    root->setProperty ("protocol", 1);
    root->setProperty ("revision", revision);
    root->setProperty ("rig", juce::String());
    root->setProperty ("pageName", "Live");
    root->setProperty ("widgets", items);

    return juce::JSON::toString (juce::var (root), true);
}

std::vector<VisualView::AndroidValue> VisualView::buildAndroidValues() const
{
    std::vector<AndroidValue> values;
    const auto now = juce::Time::currentTimeMillis();

    for (const auto& widget : widgets)
    {
        if (! widget.showOnPhone || widget.type == Widget::Type::label)
            continue;

        // never echo the widget the phone is currently touching
        const auto touched = phoneTouchMs.find (widget.id);

        if (touched != phoneTouchMs.end() && now - touched->second < 600)
            continue;

        const auto previous = lastSentValues.find (widget.id);

        if (previous != lastSentValues.end()
            && std::abs (previous->second - widget.value) < 0.001f)
            continue;   // unchanged: nothing to send

        // recorded only after the link accepts the line, so a full queue
        // retries the value next tick instead of losing it
        AndroidValue entry;
        entry.id = widget.id;
        entry.value = widget.value;
        entry.line = "{\"type\":\"value\",\"id\":\"w" + juce::String (widget.id)
                     + "\",\"v\":" + juce::String (widget.value, 3) + "}";
        values.push_back (std::move (entry));
    }

    return values;
}

void VisualView::markAndroidValueSent (int id, float value)
{
    lastSentValues[id] = value;
}

void VisualView::applyAndroidSet (const juce::String& id, float value)
{
    if (! id.startsWith ("w"))
        return;

    const int widgetId = id.substring (1).getIntValue();
    const int index = widgetIndex (widgetId);

    if (index < 0)
        return;

    phoneTouchMs[widgetId] = juce::Time::currentTimeMillis();
    lastSentValues[widgetId] = value;   // don't echo it straight back

    setWidgetValue (index, juce::jlimit (0.0f, 1.0f, value));

    if (widgets[(size_t) index].pairId >= 0)
        applyPairMute (widgets[(size_t) index]);
}

bool VisualView::beginAndroidLearn (const juce::String& id)
{
    if (! id.startsWith ("w"))
        return false;

    auto* widget = findWidget (id.substring (1).getIntValue());

    if (widget == nullptr || widget->nodeId < 0 || widget->paramIndex < 0)
        return false;

    if (! engine.beginCcLearn (widget->nodeId, widget->paramIndex))
        return false;

    learnTarget = widget->id;
    learnNodeId = widget->nodeId;
    phoneLearnId = id;
    quickLearning = false;
    learnStartedMs = juce::Time::getMillisecondCounterHiRes();
    inspectorStatus.setText ("Learning from the phone: move a control", juce::dontSendNotification);
    juce::Logger::writeToLog ("[surface] link: learn armed for " + id);
    return true;
}


void VisualView::setWidgetValue (int index, float newValue)
{
    if (! juce::isPositiveAndBelow (index, (int) widgets.size()))
        return;

    auto& widget = widgets[(size_t) index];
    widget.value = juce::jlimit (0.0f, 1.0f, newValue);

    // a muted fader keeps the level you set for unmute, but its output stays at
    // zero; without this, moving a muted fader would play, and unmute would
    // restore the position from before the move
    if (widget.type == Widget::Type::fader && widget.value > 0.0f)
    {
        for (auto& other : widgets)
        {
            if (other.type != Widget::Type::button || other.pairId != widget.id
                || other.value <= 0.5f)
                continue;

            other.storedValue = widget.value;
            widget.value = 0.0f;
            break;
        }
    }

    if (widget.nodeId >= 0 && widget.paramIndex >= 0)
        if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget.nodeId)))
            node->setParameterValue (widget.paramIndex, widget.value);

    if (widget.cc >= 0)
    {
        const auto message = juce::MidiMessage::controllerEvent (
            juce::jlimit (1, 16, widget.channel), juce::jlimit (0, 127, widget.cc),
            (int) std::round (widget.value * 127.0f));

        engine.sendMidiMessage (message);
        engine.sendMidiOut (message);   // lights the knob on the hardware
    }

    repaint (canvasArea);
}

void VisualView::syncFromPlugin()
{
    bool changed = false;

    for (auto& widget : widgets)
    {
        if (widget.nodeId < 0 || widget.paramIndex < 0 || widget.type == Widget::Type::label)
            continue;

        if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget.nodeId)))
        {
            const float current = node->getParameterValue (widget.paramIndex);

            if (std::abs (current - widget.value) > 0.002f)
            {
                widget.value = current;
                changed = true;
            }
        }
    }

    if (changed)
        repaint (canvasArea);
}

void VisualView::timerCallback()
{
    engine.pumpMidiEvents();
    syncFromPlugin();

    if (animating)
    {
        const float target = editMode ? 1.0f : 0.0f;
        inspectorSlide += (target - inspectorSlide) * 0.35f;

        if (std::abs (target - inspectorSlide) < 0.01f)
        {
            inspectorSlide = target;
            animating = false;
            startTimerHz (30);
        }

        resized();
        repaint();
    }

    if (pressGlow > 0.01f)
    {
        pressGlow *= 0.72f;
        repaint (canvasArea);

        if (pressGlow <= 0.01f)
        {
            pressGlow = 0.0f;

            if (! animating)
                startTimerHz (30);
        }
    }

    const double nowMs = juce::Time::getMillisecondCounterHiRes();

    if ((engine.isParameterLearning() || engine.isCcLearning()) && nowMs - learnStartedMs > 30000.0)
    {
        engine.cancelParameterLearn();
        engine.cancelCcLearn();
        learnTarget = -1;
        phoneLearnId.clear();
        quickLearning = false;
        inspectorStatus.setText ("Learn timed out. Press Learn again and move the control within 30 seconds.",
                                 juce::dontSendNotification);
    }

    int channel = 0;
    const int learnedCc = engine.takeLearnedCc (channel);

    if (learnedCc >= 0)
    {
        // bind to the widget that armed the learn, not whatever is selected now
        if (auto* widget = findWidget (learnTarget))
        {
            widget->cc = learnedCc;
            widget->channel = juce::jmax (1, channel);
            saveLayout();
            updateInspector();
            inspectorStatus.setText ("Learned CC " + juce::String (learnedCc)
                                         + " on channel " + juce::String (channel),
                                     juce::dontSendNotification);

            if (phoneLearnId.isNotEmpty())
            {
                if (onPhoneLearned)
                    onPhoneLearned (phoneLearnId, widget->channel, learnedCc);

                phoneLearnId.clear();
            }
        }

        learnTarget = -1;
        quickLearning = false;
    }

    const int learnedParam = engine.takeLearnedParameter();

    if (learnedParam >= 0)
    {
        auto* widget = findWidget (learnTarget);

        if (widget == nullptr)
            widget = findWidget (selectedWidget);

        if (widget != nullptr)
        {
            // the learn started on a device; remember it on the widget too
            widget->paramIndex = learnedParam;

            widget->nodeId = learnNodeId;

            if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget->nodeId)))
            {
                widget->label = node->getParameterName (learnedParam);
                inspectorStatus.setText ("Learned " + widget->label, juce::dontSendNotification);
            }

            saveLayout();
            updateInspector();
            repaint();

            // quick learn: now that the parameter is known, arm the CC capture
            if (quickLearning)
            {
                quickLearning = false;
                learnTarget = widget->id;
                learnStartedMs = juce::Time::getMillisecondCounterHiRes();

                if (engine.beginCcLearn (widget->nodeId, widget->paramIndex))
                    inspectorStatus.setText ("Now move a fader or knob to map it", juce::dontSendNotification);
                else
                    inspectorStatus.setText ("Could not arm MIDI learn for this parameter", juce::dontSendNotification);
            }
            else
            {
                learnTarget = -1;
                quickLearning = false;
            }
        }
    }

    if (editMode && selectedWidget >= 0)
        refreshSelectionText();
}

void VisualView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    // canvas
    auto canvas = canvasArea.toFloat().reduced (0.5f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (canvas, 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (canvas, 8.0f, 1.0f);

    {
        juce::Graphics::ScopedSaveState state (g);
        g.setOrigin (canvasArea.getPosition());
        g.reduceClipRegion (canvasArea.withPosition (0, 0));

        for (const auto& widget : widgets)
            paintWidget (g, widget, editMode && widget.id == selectedWidget);

        // alignment guides while dragging in edit mode
        if (editMode && (guideX >= 0 || guideY >= 0))
        {
            g.setColour (SCol::accent.withAlpha (0.55f));

            if (guideX >= 0)
                g.fillRect (guideX, 0, 1, canvasArea.getHeight());

            if (guideY >= 0)
                g.fillRect (0, guideY, canvasArea.getWidth(), 1);
        }
    }

    // perform strip
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (performArea.toFloat().reduced (0.5f), 8.0f);
    g.setColour (SCol::line);
    g.drawRoundedRectangle (performArea.toFloat().reduced (0.5f), 8.0f, 1.0f);

    // inspector
    if (editMode)
    {
        g.setColour (SCol::panel);
        g.fillRoundedRectangle (inspectorArea.toFloat().reduced (0.5f), 8.0f);
        g.setColour (SCol::line);
        g.drawRoundedRectangle (inspectorArea.toFloat().reduced (0.5f), 8.0f, 1.0f);

        const int x = inspectorArea.getX() + 14;
        const int y = inspectorArea.getY() + 42;

        g.setColour (SCol::dim);
        g.setFont (uiFont (10.0f, true));

        if (selectedTab == 1)
        {
            g.drawText ("PARAMETER TARGET", x, y, 220, 14, juce::Justification::centredLeft);
        }
        else if (selectedTab == 2)
        {
            g.drawText ("HARDWARE CC", x, y, 220, 14, juce::Justification::centredLeft);
            g.drawText ("CC and channel are stored with the widget.",
                        x, y + 84, 420, 14, juce::Justification::centredLeft);
        }
        else if (selectedTab == 3)
        {
            g.drawText ("LABEL", x, y, 220, 14, juce::Justification::centredLeft);
            g.drawText ("COLOUR", x, y + 44, 220, 14, juce::Justification::centredLeft);
        }
    }
}

void VisualView::paintWidget (juce::Graphics& g, const Widget& widget, bool selected)
{
    static const juce::Colour colours[10] { juce::Colour (0xff2dd4bf), juce::Colour (0xff60a5fa),
                                            juce::Colour (0xffa78bfa), juce::Colour (0xfffbbf24),
                                            juce::Colour (0xfff472b6), juce::Colour (0xff94a3b8),
                                            juce::Colour (0xff4ade80), juce::Colour (0xff22d3ee),
                                            juce::Colour (0xfffb923c), juce::Colour (0xfff87171) };

    const auto colour = colours[juce::jlimit (0, 9, widget.colour)];
    const auto displayColour = colour.brighter (0.35f * pressGlow);
    const auto area = widget.bounds;

    if (widget.type == Widget::Type::fader)
    {
        // liquid tank: one solid block of colour, width follows the widget
        const int trackWidth = juce::jlimit (12, 64, area.getWidth() - 16);
        const int trackTop = area.getY() + 16;
        const int trackBottom = area.getBottom() - 18;
        const auto track = juce::Rectangle<int> (area.getCentreX() - trackWidth / 2, trackTop,
                                                 trackWidth, juce::jmax (10, trackBottom - trackTop));

        g.setColour (SCol::panelAlt);
        g.fillRoundedRectangle (track.toFloat(), 6.0f);

        const float fill = juce::jlimit (0.0f, 1.0f, widget.value);
        const int handleY = track.getBottom() - (int) (fill * (float) track.getHeight());
        auto filled = track.withTop (handleY);

        if (filled.getHeight() > 1)
        {
            g.setColour (displayColour);
            g.fillRoundedRectangle (filled.toFloat(), 6.0f);
        }

        g.setColour (displayColour.brighter (0.35f));
        g.setFont (uiFont (10.5f, true));
        g.drawText (juce::String ((int) std::round (fill * 100.0f)) + "%",
                    area.getX(), area.getY(), area.getWidth(), 14,
                    juce::Justification::centred);

        g.setColour (SCol::text);
        g.setFont (uiFont (10.0f, true));
        g.drawText (widget.label, area.getX(), area.getBottom() - 16, area.getWidth(), 14,
                    juce::Justification::centred);
    }
    else if (widget.type == Widget::Type::knob)
    {
        const int size = juce::jmin (area.getWidth(), area.getHeight() - 18);
        auto knob = juce::Rectangle<float> ((float) area.getCentreX() - (float) size * 0.5f,
                                            (float) area.getY() + 4.0f, (float) size, (float) size);
        auto knobArea = knob.reduced (4.0f);

        const float startAngle = juce::MathConstants<float>::pi * 1.25f;
        const float endAngle = juce::MathConstants<float>::pi * 2.75f;
        const float angle = startAngle + widget.value * (endAngle - startAngle);

        juce::Path background;
        background.addCentredArc (knobArea.getCentreX(), knobArea.getCentreY(),
                                  knobArea.getWidth() * 0.5f, knobArea.getHeight() * 0.5f,
                                  0.0f, startAngle, endAngle, true);
        g.setColour (SCol::panelAlt);
        g.strokePath (background, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc (knobArea.getCentreX(), knobArea.getCentreY(),
                             knobArea.getWidth() * 0.5f, knobArea.getHeight() * 0.5f,
                             0.0f, startAngle, angle, true);
        g.setColour (displayColour);
        g.strokePath (value, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        g.setColour (SCol::text);
        g.drawLine (juce::Line<float> (knobArea.getCentreX(), knobArea.getCentreY(),
                                       knobArea.getCentreX() + std::cos (angle - juce::MathConstants<float>::halfPi) * knobArea.getWidth() * 0.36f,
                                       knobArea.getCentreY() + std::sin (angle - juce::MathConstants<float>::halfPi) * knobArea.getHeight() * 0.36f),
                    2.0f);
    }
    else if (widget.type == Widget::Type::button)
    {
        const bool on = widget.value > 0.5f;
        g.setColour (on ? colour.withAlpha (0.9f) : SCol::panelAlt);
        g.fillRoundedRectangle (area.toFloat(), 6.0f);
        g.setColour (on ? colour : SCol::line);
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.0f);

        g.setColour (on ? SCol::bg : SCol::text);
        g.setFont (uiFont (11.0f, true));
        g.drawText (widget.label, area.reduced (6, 0), juce::Justification::centred);
    }
    else
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (11.0f));
        g.drawText (widget.label, area, juce::Justification::centredLeft);
    }

    if (selected)
    {
        g.setColour (SCol::accent);
        g.drawRoundedRectangle (area.toFloat().expanded (2.0f), 6.0f, 1.5f);
        g.fillRect (area.getRight() - 7, area.getBottom() - 7, 9, 9);
    }

    if (editMode && selectedWidget >= 0 && widget.id == selectedWidget
        && (engine.isCcLearning() || engine.isParameterLearning()))
    {
        // obvious "waiting for a move" state
        g.setColour (SCol::accent.withAlpha (0.75f));
        g.drawRoundedRectangle (area.toFloat().expanded (4.0f), 8.0f, 2.0f);
    }
}

void VisualView::resized()
{
    auto area = getLocalBounds();
    toolbarArea = {};

    auto bottomStrip = area.removeFromBottom (124);
    performArea = bottomStrip.removeFromLeft (128);
    keyboardArea = bottomStrip;

    pitchLabel.setBounds (performArea.getX() + 10, performArea.getY(), 44, 14);
    pitchLabel.setJustificationType (juce::Justification::centred);
    modLabel.setBounds (performArea.getX() + 74, performArea.getY(), 44, 14);
    modLabel.setJustificationType (juce::Justification::centred);

    const int sliderTop = performArea.getY() + 18;
    const int sliderHeight = juce::jmax (40, performArea.getHeight() - 24);

    pitch.setBounds (performArea.getX() + 10, sliderTop, 44, sliderHeight);
    mod.setBounds (performArea.getX() + 74, sliderTop, 44, sliderHeight);

    if (editMode)
    {
        // side panel: the canvas narrows instead of being covered
        const int targetWidth = juce::jlimit (240, 340, getWidth() / 4);
        inspectorArea = area.removeFromRight (juce::jmax (0, (int) ((float) targetWidth * inspectorSlide)));
    }
    else
    {
        inspectorArea = {};
    }

    canvasArea = area.reduced (10, 4);

    editButton.setBounds (canvasArea.getRight() - 92, canvasArea.getY() + 8, 84, 28);

    if (! layoutLoaded && canvasArea.getWidth() > 100)
    {
        makeDefaultWidgets();
        layoutLoaded = true;
    }

    // widgets are clipped by the canvas, never dragged around to make them fit
    if (layoutNeedsScaling && canvasArea.getWidth() > 160 && canvasArea.getHeight() > 120)
    {
        int right = 0;
        int bottom = 0;

        for (const auto& widget : widgets)
        {
            right = juce::jmax (right, widget.bounds.getRight());
            bottom = juce::jmax (bottom, widget.bounds.getBottom());
        }

        const float scale = juce::jmin (1.0f,
                                       juce::jmin ((float) (canvasArea.getWidth() - 8) / (float) juce::jmax (1, right),
                                                   (float) (canvasArea.getHeight() - 8) / (float) juce::jmax (1, bottom)));

        if (scale < 0.999f)
        {
            for (auto& widget : widgets)
            {
                widget.bounds = juce::Rectangle<int> (juce::roundToInt ((float) widget.bounds.getX() * scale),
                                                      juce::roundToInt ((float) widget.bounds.getY() * scale),
                                                      juce::jmax (44, juce::roundToInt ((float) widget.bounds.getWidth() * scale)),
                                                      juce::jmax (40, juce::roundToInt ((float) widget.bounds.getHeight() * scale)));
            }
        }

        layoutNeedsScaling = false;
    }

    if (keyboard != nullptr)
    {
        keyboard->setBounds (keyboardArea.getX() + 6, keyboardArea.getY(),
                             juce::jmax (100, keyboardArea.getWidth() - 108),
                             keyboardArea.getHeight());

        // white keys stretch so the keyboard always fills its strip
        keyboard->setKeyWidth (juce::jmax (8.0f,
                                           (float) keyboard->getWidth() / 36.0f));

        const int buttonX = keyboardArea.getRight() - 94;
        octaveDown.setBounds (buttonX, keyboardArea.getY() + 20, 88, 26);
        octaveUp.setBounds (buttonX, keyboardArea.getY() + 50, 88, 26);
    }

    const int contentX = inspectorArea.getX() + 12;
    const int contentW = juce::jmax (80, inspectorArea.getWidth() - 24);
    const int half = juce::jmax (50, (contentW - 6) / 2);
    int y = inspectorArea.getY() + 10;

    for (int i = 0; i < 4; ++i)
        tabButtons[i].setBounds (contentX + (i % 2) * (half + 6), y + (i / 2) * 30, half, 26);

    y += 68;

    addFaderButton.setBounds (contentX, y, half, 26);
    addKnobButton.setBounds (contentX + half + 6, y, half, 26);
    y += 32;
    addButtonButton.setBounds (contentX, y, half, 26);
    addLabelButton.setBounds (contentX + half + 6, y, half, 26);
    y += 32;
    deleteWidget.setBounds (contentX, y, half, 26);
    duplicateWidget.setBounds (contentX + half + 6, y, half, 26);
    y += 34;

    deviceBox.setBounds (contentX, y, contentW, 26);
    y += 32;
    parameterBox.setBounds (contentX, y, contentW, 26);
    y += 32;
    paramLearn.setBounds (contentX, y, half, 26);
    paramClear.setBounds (contentX + half + 6, y, half, 26);
    y += 34;

    midiLearn.setBounds (contentX, y, half, 26);
    midiClear.setBounds (contentX + half + 6, y, half, 26);
    y += 34;
    quickLearn.setBounds (contentX, y, contentW, 26);
    y += 34;
    showOnPhone.setBounds (contentX, y, contentW, 24);
    y += 30;

    labelEditor.setBounds (contentX, y, juce::jmax (60, contentW - 78), 26);
    applyLabel.setBounds (contentX + contentW - 72, y, 72, 26);
    y += 34;

    const int swatch = juce::jmax (24, (contentW - 4) / 5);

    for (int i = 0; i < 10; ++i)
        colourButtons[i].setBounds (contentX + (i % 5) * swatch, y + (i / 5) * 30,
                                    swatch - 4, 26);

    y += 66;
    toggleMode.setBounds (contentX, y, contentW, 24);

    inspectorStatus.setBounds (inspectorArea.getX() + 12, inspectorArea.getBottom() - 24,
                               inspectorArea.getWidth() - 24, 18);
}

void VisualView::mouseDown (const juce::MouseEvent& e)
{
    if (! canvasArea.contains (e.getPosition()))
        return;

    const auto local = e.getPosition() - canvasArea.getPosition();
    const int hit = widgetAt (local);

    if (editMode)
    {
        selectedWidget = hit;

        if (auto* widget = findWidget (selectedWidget))
        {
            const auto handle = juce::Rectangle<int> (widget->bounds.getRight() - 10,
                                                      widget->bounds.getBottom() - 10, 14, 14);
            resizingWidget = handle.contains (local);
            draggingWidget = selectedWidget;
            dragStart = local;
            dragBounds = widget->bounds;
            updateInspector();
            repaint();
        }
        else
        {
            resizingWidget = false;
            draggingWidget = -1;
            updateInspector();
            repaint();
        }

        return;
    }

    if (hit < 0)
        return;

    selectedWidget = hit;
    pressedWidget = hit;

    if (auto* widget = findWidget (hit))
    {
        dragStart = local;
        dragStartValue = widget->value;
        draggingWidget = hit;

        const int index = (int) (std::find_if (widgets.begin(), widgets.end(),
                                               [hit] (const Widget& w) { return w.id == hit; })
                                  - widgets.begin());

        if (widget->type == Widget::Type::button)
        {
            const bool on = widget->toggle ? ! (widget->value > 0.5f) : true;
            setWidgetValue (index, on ? 1.0f : 0.0f);

            if (widget->pairId >= 0)
                applyPairMute (*widget);
        }
        else if (widget->type == Widget::Type::fader)
        {
            const float position = (float) local.getY() - (float) widget->bounds.getY() - 20.0f;
            const float height = (float) juce::jmax (1, widget->bounds.getHeight() - 38);
            setWidgetValue (index, 1.0f - position / height);
        }
        else if (widget->type == Widget::Type::knob)
        {
            dragStartValue = widget->value;
            dragStart = local;
        }
    }

    repaint();
}

void VisualView::mouseDrag (const juce::MouseEvent& e)
{
    const auto local = e.getPosition() - canvasArea.getPosition();

    if (editMode)
    {
        if (auto* widget = findWidget (draggingWidget))
        {
            auto snap = [] (int value) { return (int) std::round ((float) value / 8.0f) * 8; };

            if (resizingWidget)
            {
                const int w = snap (juce::jmax (28, dragBounds.getWidth() + local.x - dragStart.x));
                const int h = snap (juce::jmax (28, dragBounds.getHeight() + local.y - dragStart.y));

                widget->bounds.setSize (juce::jmax (24, w), juce::jmax (24, h));
            }
            else
            {
                auto position = dragBounds.getPosition()
                                    + juce::Point<int> (local.x - dragStart.x, local.y - dragStart.y);

                position.x = snap (juce::jlimit (0, juce::jmax (0, canvasArea.getWidth() - widget->bounds.getWidth()),
                                                 position.x));
                position.y = snap (juce::jlimit (0, juce::jmax (0, canvasArea.getHeight() - widget->bounds.getHeight()),
                                                 position.y));

                // alignment guides: snap to another widget's edges or centre
                guideX = -1;
                guideY = -1;

                const int width = widget->bounds.getWidth();
                const int height = widget->bounds.getHeight();

                for (const auto& other : widgets)
                {
                    if (other.id == widget->id)
                        continue;

                    const auto& b = other.bounds;

                    if (std::abs (position.x - b.getX()) <= 6)              { position.x = b.getX(); guideX = b.getX(); }
                    else if (std::abs ((position.x + width / 2) - b.getCentreX()) <= 6)
                                                                            { position.x = b.getCentreX() - width / 2; guideX = b.getCentreX(); }
                    else if (std::abs ((position.x + width) - b.getRight()) <= 6)
                                                                            { position.x = b.getRight() - width; guideX = b.getRight(); }

                    if (std::abs (position.y - b.getY()) <= 6)              { position.y = b.getY(); guideY = b.getY(); }
                    else if (std::abs ((position.y + height / 2) - b.getCentreY()) <= 6)
                                                                            { position.y = b.getCentreY() - height / 2; guideY = b.getCentreY(); }
                    else if (std::abs ((position.y + height) - b.getBottom()) <= 6)
                                                                            { position.y = b.getBottom() - height; guideY = b.getBottom(); }
                }

                widget->bounds.setPosition (position);
            }

            repaint();
        }

        return;
    }

    auto* widget = findWidget (draggingWidget);

    if (widget == nullptr)
        return;

    const int index = (int) (std::find_if (widgets.begin(), widgets.end(),
                                           [this] (const Widget& w) { return w.id == draggingWidget; })
                              - widgets.begin());

    if (widget->type == Widget::Type::fader)
    {
        const float position = (float) local.getY() - (float) widget->bounds.getY() - 20.0f;
        const float height = (float) juce::jmax (1, widget->bounds.getHeight() - 38);
        setWidgetValue (index, 1.0f - position / height);
    }
    else if (widget->type == Widget::Type::knob)
    {
        static const float scales[] { 0.5f, 1.0f, 2.0f };
        const float scale = scales[juce::jlimit (0, 2, AppConfig::get().sensitivity)];
        const float delta = (float) (dragStart.y - local.y) / (120.0f / scale);
        setWidgetValue (index, dragStartValue + delta);
    }
}

void VisualView::mouseUp (const juce::MouseEvent&)
{
    guideX = -1;
    guideY = -1;
    if (editMode)
    {
        if (auto* widget = findWidget (draggingWidget))
        {
            // keep the widget fully inside the canvas after a drag or resize
            widget->bounds.setX (juce::jlimit (0, juce::jmax (0, canvasArea.getWidth() - widget->bounds.getWidth()),
                                               widget->bounds.getX()));
            widget->bounds.setY (juce::jlimit (0, juce::jmax (0, canvasArea.getHeight() - widget->bounds.getHeight()),
                                               widget->bounds.getY()));

            saveLayout();
            repaint();
        }

        draggingWidget = -1;
        resizingWidget = false;
        return;
    }

    if (auto* widget = findWidget (draggingWidget))
        if (widget->type == Widget::Type::button && ! widget->toggle)
        {
            const int index = (int) (std::find_if (widgets.begin(), widgets.end(),
                                                   [this] (const Widget& w)
                                                   { return w.id == draggingWidget; })
                                      - widgets.begin());
            setWidgetValue (index, 0.0f);

            if (widget->pairId >= 0)
                applyPairMute (*widget);
        }

    if (pressedWidget >= 0)
    {
        pressedWidget = -1;
        pressGlow = 1.0f;

        if (! animating)
            startTimerHz (30);

        repaint (canvasArea);
    }

    draggingWidget = -1;
}

void VisualView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! canvasArea.contains (e.getPosition()))
        return;

    const int hit = widgetAt (e.getPosition() - canvasArea.getPosition());

    if (hit < 0)
        return;

    selectedWidget = hit;

    if (editMode)
    {
        renameWidget (hit);
        return;
    }

    if (auto* widget = findWidget (hit))
        if (widget->nodeId >= 0 && onOpenEditor)
            onOpenEditor (widget->nodeId);
}

void VisualView::renameWidget (int id)
{
    auto* widget = findWidget (id);

    if (widget == nullptr)
        return;

    auto* alert = new juce::AlertWindow ("Rename widget", {}, juce::MessageBoxIconType::NoIcon);
    alert->addTextEditor ("name", widget->label, "Name");
    alert->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<VisualView> safe (this);

    alert->enterModalState (true, juce::ModalCallbackFunction::create (
                                [safe, alert, id] (int result)
    {
        if (safe == nullptr)
            return;

        if (result != 1)
            return;

        auto* target = safe->findWidget (id);
        if (target == nullptr)
            return;

        const auto name = alert->getTextEditorContents ("name").trim();
        if (name.isEmpty())
            return;

        target->label = name;
        safe->saveLayout();
        safe->updateInspector();
        safe->repaint();
    }), true);
}

bool VisualView::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        if (editMode && selectedWidget >= 0)
        {
            removeSelectedWidget();
            return true;
        }
    }

    if (key == juce::KeyPress::escapeKey && editMode)
    {
        setEditMode (false);
        return true;
    }

    return false;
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
    search.onEscapeKey = [this]
    {
        // Escape must close the browser even while the search box has focus
        if (onClose)
            onClose();
    };
    addAndMakeVisible (search);

    list.setModel (this);
    list.setRowHeight (24 + juce::jlimit (0, 2, AppConfig::get().density) * 4);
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
PluginWindow::PluginWindow (const juce::String& name, juce::AudioProcessorEditor* editor,
                            bool fitToScreen)
    : DocumentWindow (name, SCol::panel, DocumentWindow::closeButton
                                               | DocumentWindow::minimiseButton
                                               | DocumentWindow::maximiseButton),
      placementKey (name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_()"))
{
    setUsingNativeTitleBar (true);
    setContentOwned (editor, true);

    // always resizable, so the user can drag the window smaller if a plugin is huge
    setResizable (true, false);

    const auto remembered = loadPlacement();

    if (fitToScreen)
    {
        // with fit on, the window is always scaled to the screen; a remembered
        // size would otherwise win and open huge again, which looked random
        fitToWorkArea (true);
    }
    else if (remembered.getWidth() > 100 && remembered.getHeight() > 80)
    {
        // position only: resizing the window resizes the editor, and an editor
        // that enforces its own size will loop
        setTopLeftPosition (remembered.getPosition());
        clampInsideWorkArea();
    }
    else
    {
        centreWithSize (getWidth(), getHeight());
        clampInsideWorkArea();
    }

    placementReady = true;
    setVisible (true);
}

void PluginWindow::clampInsideWorkArea()
{
    const juce::Point<int> centre (getScreenX() + getWidth() / 2, getScreenY() + getHeight() / 2);

    auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (centre);

    if (display == nullptr)
        display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();

    if (display == nullptr)
        return;

    const auto bounds = display->userBounds.toNearestInt();
    const int x = juce::jlimit (bounds.getX(), juce::jmax (bounds.getX(), bounds.getRight() - getWidth()),
                                getX());
    const int y = juce::jlimit (bounds.getY(), juce::jmax (bounds.getY(), bounds.getBottom() - 60),
                                getY());

    setTopLeftPosition (x, y);   // position only, never resize the editor
}

PluginWindow::~PluginWindow()
{
    savePlacement();
}

juce::File PluginWindow::placementFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Surface")
               .getChildFile ("plugin-windows.txt");
}

juce::Rectangle<int> PluginWindow::loadPlacement() const
{
    juce::StringArray lines;
    lines.addLines (placementFile().loadFileAsString());

    for (const auto& line : lines)
    {
        if (! line.startsWith (placementKey + "|"))
            continue;

        auto parts = juce::StringArray::fromTokens (line.fromFirstOccurrenceOf ("|", false, false), "|", "");
        parts.removeEmptyStrings();

        if (parts.size() >= 4)
            return { parts[0].getIntValue(), parts[1].getIntValue(),
                     parts[2].getIntValue(), parts[3].getIntValue() };
    }

    return {};
}

void PluginWindow::savePlacement() const
{
    if (placementKey.isEmpty())
        return;

    const auto file = placementFile();
    file.getParentDirectory().createDirectory();

    juce::StringArray lines;
    lines.addLines (file.loadFileAsString());

    const auto entry = placementKey + "|" + juce::String (getX()) + "|" + juce::String (getY())
                           + "|" + juce::String (getWidth()) + "|" + juce::String (getHeight());

    bool replaced = false;

    for (auto& line : lines)
    {
        if (line.startsWith (placementKey + "|"))
        {
            line = entry;
            replaced = true;
            break;
        }
    }

    if (! replaced)
        lines.add (entry);

    file.replaceWithText (lines.joinIntoString ("\n"));
}

void PluginWindow::fitToWorkArea (bool centreIfUnplaced)
{
    auto& displays = juce::Desktop::getInstance().getDisplays();
    auto* display = displays.getDisplayForPoint (juce::Desktop::getInstance().getMousePosition());

    if (display == nullptr)
        display = displays.getPrimaryDisplay();

    if (display == nullptr)
        return;

    // logical pixels, so this already accounts for the system scaling
    const auto area = display->userBounds.toNearestInt();

    // NEVER resize the window to the screen here. DocumentWindow resizes its
    // content when the window shrinks, and an editor that enforces its own size
    // inside resized() then loops forever - which is exactly what KORG's editor
    // does. We only move the window so its title bar is reachable.
    const int width = getWidth();
    const int height = getHeight();

    int x = centreIfUnplaced ? area.getCentreX() - width / 2 : getX();
    int y = centreIfUnplaced ? area.getY() + 20 : getY();

    x = juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - width), x);
    y = juce::jlimit (area.getY(), juce::jmax (area.getY(), area.getBottom() - 60), y);

    setTopLeftPosition (x, y);   // position only: no resize, no constrainer

    if (width > area.getWidth() || height > area.getHeight())
        juce::Logger::writeToLog ("[surface] plugin window " + juce::String (width) + "x"
                                  + juce::String (height) + " is larger than the work area "
                                  + area.toString() + "; left at natural size");
}

//==============================================================================
SettingsView::SettingsView (Engine& e)
    : engine (e),
      audio (e.deviceManager(), 0, 2, 0, 2, false, false, true, false)
{
    setOpaque (true);

    const juce::StringArray names { "Audio", "MIDI", "Routing", "Plugins",
                                    "Appearance", "Session", "Shortcuts", "About" };

    for (int i = 0; i < 8; ++i)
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
    audioHint.setText ({}, juce::dontSendNotification);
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
                          &openDataFolder, &openLog, &midiRefresh, &panicButton,
                          &clearMidiMappings })
        addChildComponent (*button);

    midiHint.setFont (uiFont (10.5f));
    midiHint.setColour (juce::Label::textColourId, SCol::dim);
    midiHint.setText ({}, juce::dontSendNotification);
    addChildComponent (midiHint);

    midiMonitor.setFont (uiFont (10.5f));
    midiMonitor.setColour (juce::Label::textColourId, SCol::dim);
    midiMonitor.setJustificationType (juce::Justification::topLeft);
    addChildComponent (midiMonitor);

    midiMapInfo.setFont (uiFont (10.5f));
    midiMapInfo.setColour (juce::Label::textColourId, SCol::text);
    midiMapInfo.setJustificationType (juce::Justification::topLeft);
    addChildComponent (midiMapInfo);

    midiChannel.addItem ("All channels", 1);

    for (int channel = 1; channel <= 16; ++channel)
        midiChannel.addItem ("Channel " + juce::String (channel), channel + 1);

    midiChannel.setSelectedId (AppConfig::get().midiChannelFilter + 1, juce::dontSendNotification);
    midiChannel.onChange = [this]
    {
        AppConfig::get().midiChannelFilter = midiChannel.getSelectedId() - 1;
        AppConfig::get().save();
        engine.setMidiChannelFilter (AppConfig::get().midiChannelFilter);
    };
    addChildComponent (midiChannel);

    for (int semitones = -24; semitones <= 24; ++semitones)
        midiTranspose.addItem (semitones == 0 ? juce::String ("No transpose")
                                              : juce::String (semitones > 0 ? "+" : "")
                                                    + juce::String (semitones),
                               semitones + 25);

    midiTranspose.setSelectedId (AppConfig::get().midiTranspose + 25, juce::dontSendNotification);
    midiTranspose.onChange = [this]
    {
        AppConfig::get().midiTranspose = midiTranspose.getSelectedId() - 25;
        AppConfig::get().save();
        engine.setMidiTranspose (AppConfig::get().midiTranspose);
    };
    addChildComponent (midiTranspose);

    midiVelocity.addItem ("Linear", 1);
    midiVelocity.addItem ("Soft", 2);
    midiVelocity.addItem ("Hard", 3);
    midiVelocity.setSelectedId (AppConfig::get().velocityCurve + 1, juce::dontSendNotification);
    midiVelocity.onChange = [this]
    {
        AppConfig::get().velocityCurve = midiVelocity.getSelectedId() - 1;
        AppConfig::get().save();
        engine.setVelocityCurve (AppConfig::get().velocityCurve);
    };
    addChildComponent (midiVelocity);

    midiOutput.onChange = [this]
    {
        const int index = midiOutput.getSelectedId() - 1;

        if (juce::isPositiveAndBelow (index, midiOutputIds.size()))
            engine.setMidiOutputDevice (midiOutputIds[index]);
        else
            engine.setMidiOutputDevice ({});
    };
    addChildComponent (midiOutput);

    midiRefresh.onClick = [this] { rebuildMidiInputs(); };

    autoMidiInputs.setClickingTogglesState (true);
    autoMidiInputs.setToggleState (AppConfig::get().autoEnableMidiInputs, juce::dontSendNotification);
    autoMidiInputs.onClick = [this]
    {
        AppConfig::get().autoEnableMidiInputs = autoMidiInputs.getToggleState();
        AppConfig::get().save();
        engine.setAutoEnableMidiInputs (autoMidiInputs.getToggleState());
    };
    addChildComponent (autoMidiInputs);

    // shortcuts list
    shortcutsInfo.setFont (uiFont (12.5f));
    shortcutsInfo.setColour (juce::Label::textColourId, SCol::text);
    shortcutsInfo.setJustificationType (juce::Justification::topLeft);
    shortcutsInfo.setText ("Session\n"
                           "  Ctrl+S          Save\n"
                           "  Ctrl+Shift+S    Save as\n"
                           "  Ctrl+O          Open\n"
                           "  Ctrl+N          New session\n"
                           "\n"
                           "Tabs\n"
                           "  Ctrl+1 .. Ctrl+5   Wiring, Mix, Visual, Metronome, Settings\n"
                           "\n"
                           "Wiring\n"
                           "  Ctrl+D          Duplicate device\n"
                           "  Delete          Remove device\n"
                           "  B               Bypass device\n"
                           "  Ctrl+P          Panic (all notes off)\n"
                           "  Double-click    Open the plugin editor\n"
                           "  Right-click     Device or canvas menu\n"
                           "\n"
                           "Visual\n"
                           "  Ctrl+E          Edit mode\n"
                           "  Delete          Remove widget\n"
                           "  Ctrl+D          Duplicate widget\n"
                           "  Double-click    Rename widget\n"
                           "\n"
                           "Metronome\n"
                           "  Space           Click on / off\n",
                           juce::dontSendNotification);
    addChildComponent (shortcutsInfo);

    routing = std::make_unique<PartsView> (engine);
    addChildComponent (*routing);
    panicButton.onClick = [this] { engine.panic(); };
    clearMidiMappings.onClick = [this]
    {
        engine.clearAllCcMappings();
        refresh();
    };

    addChildComponent (scanAtLaunch);
    addChildComponent (rememberWindow);
    addChildComponent (zoomBox);
    addChildComponent (lightModeToggle);
    addChildComponent (densityBox);

    densityBox.addItem ("Compact", 1);
    densityBox.addItem ("Normal", 2);
    densityBox.addItem ("Roomy", 3);
    densityBox.setSelectedId (juce::jlimit (1, 3, AppConfig::get().density + 1),
                              juce::dontSendNotification);
    densityBox.onChange = [this]
    {
        AppConfig::get().density = densityBox.getSelectedId() - 1;
        AppConfig::get().save();
        applyAppearance();
    };

    lightModeToggle.setToggleState (AppConfig::get().lightMode, juce::dontSendNotification);
    lightModeToggle.onClick = [this]
    {
        AppConfig::get().lightMode = lightModeToggle.getToggleState();
        AppConfig::get().save();
        applyAppearance();
    };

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

    addChildComponent (pluginPathBox);
    addChildComponent (addPluginPath);
    addChildComponent (removePluginPath);

    pluginOnTop.setClickingTogglesState (true);
    pluginOnTop.setToggleState (AppConfig::get().pluginWindowsOnTop, juce::dontSendNotification);
    pluginOnTop.onClick = [this]
    {
        AppConfig::get().pluginWindowsOnTop = pluginOnTop.getToggleState();
        AppConfig::get().save();

        if (onPluginOnTopChanged)
            onPluginOnTopChanged();
    };
    addChildComponent (pluginOnTop);

    rebuildMidiInputs();
    showSection (audioSection);
    refresh();
    startTimerHz (2);
}

void SettingsView::rebuildMidiInputs()
{
    midiInputButtons.clear();
    midiInputIds.clear();

    midiOutput.clear (juce::dontSendNotification);
    midiOutputIds.clear();
    midiOutput.addItem ("No output", 1);
    midiOutputIds.add (juce::String());

    const auto outputs = juce::MidiOutput::getAvailableDevices();

    for (const auto& output : outputs)
    {
        midiOutputIds.add (output.identifier);
        midiOutput.addItem (output.name, midiOutputIds.size());
    }

    {
        const auto current = engine.getMidiOutputDevice();
        const int index = juce::jmax (0, midiOutputIds.indexOf (current));

        if (index == 0 && current.isNotEmpty())
            midiOutput.setSelectedId (1, juce::dontSendNotification);
        else
            midiOutput.setSelectedId (index + 1, juce::dontSendNotification);
    }

    const auto inputs = juce::MidiInput::getAvailableDevices();

    for (const auto& input : inputs)
    {
        auto* button = midiInputButtons.add (new juce::ToggleButton (input.name));
        button->setClickingTogglesState (true);
        button->setToggleState (engine.deviceManager().isMidiInputDeviceEnabled (input.identifier),
                                juce::dontSendNotification);
        button->onClick = [this, identifier = input.identifier, button]
        {
            engine.deviceManager().setMidiInputDeviceEnabled (identifier,
                                                             button->getToggleState());
        };
        addChildComponent (button);
        button->setVisible (section == midiSection);
        midiInputIds.add (input.identifier);
    }

    if (inputs.isEmpty())
    {
        auto* button = midiInputButtons.add (new juce::ToggleButton ("No MIDI inputs found"));
        button->setEnabled (false);
        addChildComponent (button);
        button->setVisible (section == midiSection);
    }

    resized();
    repaint();
}

void SettingsView::rebuildPluginPaths()
{
    pluginPathBox.clear (juce::dontSendNotification);

    const auto& paths = engine.getExtraPluginPaths();

    for (int i = 0; i < paths.size(); ++i)
        pluginPathBox.addItem (paths[i].getFullPathName(), i + 1);

    if (paths.isEmpty())
        pluginPathBox.addItem ("Standard VST3 folders only", 1);
    else
        pluginPathBox.setSelectedId (1, juce::dontSendNotification);
}

void SettingsView::showSection (int index)
{
    section = juce::jlimit (0, 7, index);

    for (int i = 0; i < 8; ++i)
        nav[i].setToggleState (i == section, juce::dontSendNotification);

    audio.setVisible (section == audioSection);
    audioHint.setVisible (section == audioSection);

    for (auto* component : { (juce::Component*) &midiHint, (juce::Component*) &midiMonitor,
                             (juce::Component*) &midiMapInfo, (juce::Component*) &midiChannel,
                             (juce::Component*) &midiTranspose, (juce::Component*) &midiVelocity,
                             (juce::Component*) &midiOutput,
                             (juce::Component*) &midiRefresh, (juce::Component*) &panicButton,
                             (juce::Component*) &autoMidiInputs,
                             (juce::Component*) &clearMidiMappings })
        component->setVisible (section == midiSection);

    for (auto* button : midiInputButtons)
        button->setVisible (section == midiSection);

    for (auto* component : { (juce::Component*) &pluginInfo, (juce::Component*) &scan,
                             (juce::Component*) &clearPlugins, (juce::Component*) &scanAtLaunch,
                             (juce::Component*) &pluginPathBox, (juce::Component*) &addPluginPath,
                             (juce::Component*) &removePluginPath, (juce::Component*) &pluginOnTop,
                             (juce::Component*) &fitPluginWindows })
        component->setVisible (section == pluginsSection);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setVisible (section == appearanceSection);

    zoomBox.setVisible (section == appearanceSection);
    rememberWindow.setVisible (section == appearanceSection);
    lightModeToggle.setVisible (section == appearanceSection);
    densityBox.setVisible (section == appearanceSection);
    sensitivityBox.setVisible (section == appearanceSection);

    sessionInfo.setVisible (section == sessionSection);

    for (auto* component : { (juce::Component*) &save, (juce::Component*) &saveAs,
                             (juce::Component*) &load, (juce::Component*) &fresh })
        component->setVisible (section == sessionSection);

    versionInfo.setVisible (section == aboutSection);
    openDataFolder.setVisible (section == aboutSection);
    openLog.setVisible (section == aboutSection);

    if (routing != nullptr)
    {
        routing->setVisible (section == routingSection);

        if (section == routingSection)
            routing->rebuildCombos();
    }

    shortcutsInfo.setVisible (section == shortcutsSection);

    refresh();
    resized();
    repaint();
}

void SettingsView::applyAppearance()
{
    applyTheme (AppConfig::get().lightMode);
    applyAccent (AppConfig::get().accent);

    if (auto* top = getTopLevelComponent())
        restyleTree (*top);
    else
        restyleTree (*this);

    for (int i = 0; i < numAccentPresets; ++i)
    {
        accentButtons[i].setColour (juce::TextButton::buttonColourId,
                                     juce::Colour (getAccentPreset (i).accent).withAlpha (0.4f));
        accentButtons[i].setColour (juce::TextButton::buttonOnColourId,
                                     juce::Colour (getAccentPreset (i).accent));
    }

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

    pluginInfo.setText (juce::String (count) + " device" + (count == 1 ? "" : "s"),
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

    rememberWindow.setToggleState (AppConfig::get().rememberWindow, juce::dontSendNotification);
    lightModeToggle.setToggleState (AppConfig::get().lightMode, juce::dontSendNotification);

    if (densityBox.getSelectedId() != AppConfig::get().density + 1)
        densityBox.setSelectedId (AppConfig::get().density + 1, juce::dontSendNotification);

    scanAtLaunch.setToggleState (AppConfig::get().scanAtStartup, juce::dontSendNotification);
    pluginOnTop.setToggleState (AppConfig::get().pluginWindowsOnTop, juce::dontSendNotification);
    fitPluginWindows.setToggleState (AppConfig::get().fitPluginWindows, juce::dontSendNotification);

    if (sensitivityBox.getSelectedId() != AppConfig::get().sensitivity + 1)
        sensitivityBox.setSelectedId (AppConfig::get().sensitivity + 1, juce::dontSendNotification);

    // recent MIDI, newest last
    juce::StringArray recent;

    const auto& monitor = engine.getMidiMonitor();
    const int first = juce::jmax (0, (int) monitor.size() - 8);

    for (int i = first; i < (int) monitor.size(); ++i)
        recent.add (monitor[(size_t) i]);

    midiMonitor.setText (recent.isEmpty() ? "Waiting for MIDI..." : recent.joinIntoString ("\n"),
                         juce::dontSendNotification);
    midiMapInfo.setText (engine.describeCcMappings(), juce::dontSendNotification);

    if (section == midiSection)
    {
        const int channel = engine.getMidiChannelFilter();

        if (midiChannel.getSelectedId() != channel + 1)
            midiChannel.setSelectedId (channel + 1, juce::dontSendNotification);

        const int transpose = engine.getMidiTranspose();

        if (midiTranspose.getSelectedId() != transpose + 25)
            midiTranspose.setSelectedId (transpose + 25, juce::dontSendNotification);

        if (midiVelocity.getSelectedId() != engine.getVelocityCurve() + 1)
            midiVelocity.setSelectedId (engine.getVelocityCurve() + 1, juce::dontSendNotification);

        for (int i = 0; i < midiInputButtons.size() && i < midiInputIds.size(); ++i)
            midiInputButtons[i]->setToggleState (
                engine.deviceManager().isMidiInputDeviceEnabled (midiInputIds[i]),
                juce::dontSendNotification);
    }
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

    switch (section)
    {
        case audioSection:
            title = "Audio";
            break;
        case midiSection:
            title = "MIDI";
            break;
        case routingSection:
            title = "Routing";
            break;
        case pluginsSection:
            title = "Plugins";
            break;
        case appearanceSection:
            title = "Appearance";
            break;
        case sessionSection:
            title = "Session";
            break;
        case shortcutsSection:
            title = "Shortcuts";
            break;
        default:
            title = "About";
            break;
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (15.0f, true));
    g.drawText (title, area.getX(), area.getY(), area.getWidth(), 22,
                juce::Justification::centredLeft);

    if (section == appearanceSection)
    {
        g.setFont (uiFont (10.0f, true));
        g.drawText ("ACCENT", area.getX(), area.getY() + 56, 160, 14,
                    juce::Justification::centredLeft);
        g.drawText ("INTERFACE ZOOM", area.getX(), area.getY() + 116, 160, 14,
                    juce::Justification::centredLeft);
        g.drawText ("DENSITY", area.getX(), area.getY() + 260, 160, 14,
                    juce::Justification::centredLeft);
        g.drawText ("SENSITIVITY", area.getX() + 160, area.getY() + 260, 160, 14,
                    juce::Justification::centredLeft);
    }
    else if (section == midiSection)
    {
        const int leftWidth = juce::jmax (240, (int) ((float) area.getWidth() * 0.48f));
        const int rightX = area.getX() + leftWidth + 24;

        g.setFont (uiFont (10.0f, true));
        g.drawText ("MIDI INPUTS", area.getX(), area.getY() + 56, leftWidth, 14,
                    juce::Justification::centredLeft);
        g.drawText ("LEARNED MAPPINGS", area.getX(), area.getY() + 264, leftWidth, 14,
                    juce::Justification::centredLeft);

        g.drawText ("CHANNEL FILTER", rightX, area.getY() + 56, 180, 14,
                    juce::Justification::centredLeft);
        g.drawText ("TRANSPOSE", rightX, area.getY() + 104, 180, 14,
                    juce::Justification::centredLeft);
        g.drawText ("VELOCITY CURVE", rightX, area.getY() + 152, 180, 14,
                    juce::Justification::centredLeft);
        g.drawText ("MIDI OUTPUT", rightX, area.getY() + 200, 180, 14,
                    juce::Justification::centredLeft);
        g.drawText ("RECENT MIDI", rightX, area.getY() + 288, 180, 14,
                    juce::Justification::centredLeft);
    }
    else if (section == pluginsSection)
    {
        g.setFont (uiFont (10.0f, true));
        g.drawText ("EXTRA FOLDERS", area.getX(), area.getY() + 188, 220, 14,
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
        const int left = area.getX();
        const int top = area.getY() + 52;
        const int lineHeight = 22;
        const int labelWidth = 92;

        g.setColour (SCol::dim);
        g.setFont (uiFont (11.5f));

        g.drawText ("Surface 0.1.0  ·  JUCE 8  ·  AGPLv3", left, top, area.getWidth(), lineHeight,
                    juce::Justification::centredLeft);
        g.drawText ("Pre-fader meters · fan-out graph · VST3 hosting · ASIO",
                    left, top + lineHeight, area.getWidth(), lineHeight,
                    juce::Justification::centredLeft);

        int y = top + lineHeight * 3;

        g.drawText ("Android", left, y, labelWidth, lineHeight, juce::Justification::centredLeft);

        g.setColour (SCol::text);
        g.drawText (AndroidLink::localAddress() + ":47832   code "
                        + AndroidLink::lastPairingCode(),
                    left + labelWidth, y, area.getWidth() - labelWidth, lineHeight,
                    juce::Justification::centredLeft);

        y += lineHeight;

        g.setColour (SCol::dim);
        g.drawText ("Log", left, y, labelWidth, lineHeight, juce::Justification::centredLeft);

        g.setColour (SCol::text);
        g.drawFittedText (engine.getLogFile().getFullPathName(),
                          left + labelWidth, y, area.getWidth() - labelWidth, lineHeight,
                          juce::Justification::centredLeft, 1);
    }
}

void SettingsView::resized()
{
    auto navArea = juce::Rectangle<int> (18, 18, 120, getHeight() - 36);
    const int navHeight = juce::jlimit (20, 32, (navArea.getHeight() - 28) / 8);

    for (int i = 0; i < 8; ++i)
    {
        nav[i].setBounds (navArea.getX(), navArea.getY() + i * (navHeight + 4),
                          navArea.getWidth(), navHeight);
    }

    const auto area = contentArea();

    if (routing != nullptr)
        routing->setBounds (area.getX(), area.getY() + 44, area.getWidth(),
                            juce::jmax (120, area.getHeight() - 60));

    shortcutsInfo.setBounds (area.getX(), area.getY() + 48, area.getWidth(),
                             juce::jmax (120, area.getHeight() - 70));

    audio.setBounds (area.getX(), area.getY() + 52, area.getWidth(),
                     juce::jmax (120, area.getHeight() - 82));
    audioHint.setBounds (area.getX(), area.getBottom() - 20, area.getWidth(), 18);

    const int leftWidth = juce::jmax (240, (int) ((float) area.getWidth() * 0.48f));
    const int rightX = area.getX() + leftWidth + 24;

    for (int i = 0; i < midiInputButtons.size(); ++i)
        midiInputButtons[i]->setBounds (area.getX(), area.getY() + 76 + i * 24,
                                        leftWidth - 10, 22);

    midiRefresh.setBounds (area.getX(), area.getY() + 80 + midiInputButtons.size() * 24,
                           84, 24);
    autoMidiInputs.setBounds (area.getX() + 94, area.getY() + 80 + midiInputButtons.size() * 24,
                              260, 24);
    midiHint.setBounds (area.getX(), area.getBottom() - 20, area.getWidth(), 18);

    midiChannel.setBounds (rightX, area.getY() + 72, 180, 26);
    midiTranspose.setBounds (rightX, area.getY() + 120, 180, 26);
    midiVelocity.setBounds (rightX, area.getY() + 168, 180, 26);
    midiOutput.setBounds (rightX, area.getY() + 216, 180, 26);
    panicButton.setBounds (rightX, area.getY() + 250, 84, 26);
    clearMidiMappings.setBounds (rightX + 94, area.getY() + 250, 124, 26);
    midiMonitor.setBounds (rightX, area.getY() + 306, area.getRight() - rightX, 92);
    midiMapInfo.setBounds (area.getX(), area.getY() + 282, leftWidth - 10,
                           juce::jmax (36, area.getBottom() - area.getY() - 310));

    pluginInfo.setBounds (area.getX(), area.getY() + 52, area.getWidth(), 38);
    scan.setBounds (area.getX(), area.getY() + 102, 118, 28);
    clearPlugins.setBounds (area.getX() + 128, area.getY() + 102, 96, 28);
    scanAtLaunch.setBounds (area.getX(), area.getY() + 146, 320, 24);
    pluginPathBox.setBounds (area.getX(), area.getY() + 204, 260, 26);
    addPluginPath.setBounds (area.getX() + 270, area.getY() + 204, 110, 26);
    removePluginPath.setBounds (area.getX() + 388, area.getY() + 204, 84, 26);
    pluginOnTop.setBounds (area.getX(), area.getY() + 240, 320, 24);

    const int swatchWidth = juce::jlimit (58, 84, (area.getWidth() - 32) / numAccentPresets);

    for (int i = 0; i < numAccentPresets; ++i)
        accentButtons[i].setBounds (area.getX() + i * (swatchWidth + 8), area.getY() + 74,
                                     swatchWidth, 30);

    zoomBox.setBounds (area.getX(), area.getY() + 134, 140, 26);
    rememberWindow.setBounds (area.getX(), area.getY() + 176, 340, 24);
    lightModeToggle.setBounds (area.getX(), area.getY() + 232, 320, 24);
    densityBox.setBounds (area.getX(), area.getY() + 278, 140, 26);
    sensitivityBox.setBounds (area.getX() + 160, area.getY() + 278, 140, 26);
    fitPluginWindows.setBounds (area.getX(), area.getY() + 284, 340, 24);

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
MetronomeView::MetronomeView (Engine& e)
    : engine (e)
{
    setOpaque (true);

    styleBox.onChange = [this]
    {
        const auto names = engine.getMetronomeStyles();
        const int index = styleBox.getSelectedId() - 1;

        if (juce::isPositiveAndBelow (index, names.size()))
            engine.setMetronomeStyle (names[index]);

        deleteStyle.setEnabled (index >= 1);
    };
    addAndMakeVisible (styleBox);

    addStyle.onClick = [this] { promptAddStyle(); };
    addAndMakeVisible (addStyle);

    deleteStyle.onClick = [this]
    {
        const auto names = engine.getMetronomeStyles();
        const int index = styleBox.getSelectedId() - 1;

        if (! juce::isPositiveAndBelow (index, names.size()))
            return;

        if (! engine.deleteMetronomeStyle (names[index]))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                    "Built-in style",
                                                    "The built-in style cannot be deleted.");

        rebuildStyles();
    };
    addAndMakeVisible (deleteStyle);

    clickOn.setClickingTogglesState (true);
    clickOn.onClick = [this] { engine.setMetronomeOn (clickOn.getToggleState()); };
    addAndMakeVisible (clickOn);

    patternOn.setClickingTogglesState (true);
    patternOn.onClick = [this] { engine.setPatternEnabled (patternOn.getToggleState()); };
    addAndMakeVisible (patternOn);

    spacing.addItem ("Every beat", 1);
    spacing.addItem ("Every 2 beats", 2);
    spacing.addItem ("Every 4 beats", 3);
    spacing.onChange = [this]
    {
        static const int beats[] { 1, 2, 4 };
        engine.setClickEveryNBeats (beats[juce::jlimit (0, 2, spacing.getSelectedId() - 1)]);
    };
    addAndMakeVisible (spacing);

    bpm.setSliderStyle (juce::Slider::LinearHorizontal);
    bpm.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
    bpm.setRange (30.0, 300.0, 1.0);
    bpm.onValueChange = [this] { engine.setBpm (bpm.getValue()); };
    addAndMakeVisible (bpm);

    clickVolume.setSliderStyle (juce::Slider::LinearHorizontal);
    clickVolume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
    clickVolume.setRange (0.0, 1.5, 0.01);
    clickVolume.onValueChange = [this] { engine.setClickVolume ((float) clickVolume.getValue()); };
    addAndMakeVisible (clickVolume);

    patternVolume.setSliderStyle (juce::Slider::LinearHorizontal);
    patternVolume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);
    patternVolume.setRange (0.0, 1.5, 0.01);
    patternVolume.onValueChange = [this] { engine.setPatternVolume ((float) patternVolume.getValue()); };
    addAndMakeVisible (patternVolume);

    rebuildStyles();
    refresh();
}

void MetronomeView::rebuildStyles()
{
    styleBox.clear (juce::dontSendNotification);

    const auto names = engine.getMetronomeStyles();

    for (int i = 0; i < names.size(); ++i)
        styleBox.addItem (names[i], i + 1);

    const int index = juce::jmax (0, names.indexOf (engine.getMetronomeStyle()));
    styleBox.setSelectedId (index + 1, juce::dontSendNotification);
    deleteStyle.setEnabled (index >= 1);
}

void MetronomeView::refresh()
{
    clickOn.setToggleState (engine.isMetronomeOn(), juce::dontSendNotification);
    patternOn.setToggleState (engine.isPatternEnabled(), juce::dontSendNotification);
    bpm.setValue (engine.getBpm(), juce::dontSendNotification);
    clickVolume.setValue ((double) engine.getClickVolume(), juce::dontSendNotification);
    patternVolume.setValue ((double) engine.getPatternVolume(), juce::dontSendNotification);

    const int beats = engine.getClickEveryNBeats();
    spacing.setSelectedId (beats == 1 ? 1 : beats == 4 ? 3 : 2, juce::dontSendNotification);
}

void MetronomeView::promptAddStyle()
{
    auto* alert = new juce::AlertWindow ("New metronome style", "Name it, then pick its WAV files.",
                                         juce::MessageBoxIconType::NoIcon);
    alert->addTextEditor ("name", {}, "Name");
    alert->addButton ("Next", 1, juce::KeyPress (juce::KeyPress::returnKey));
    alert->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MetronomeView> safe (this);

    alert->enterModalState (true, juce::ModalCallbackFunction::create (
                                [safe, alert] (int result)
    {
        if (safe == nullptr || result != 1)
            return;

        const auto name = alert->getTextEditorContents ("name").trim();

        if (name.isEmpty())
            return;

        safe->pendingName = name;
        safe->clickChooser = std::make_shared<juce::FileChooser> (
            "Select the click WAV", juce::File(), "*.wav;*.aif;*.aiff");

        safe->clickChooser->launchAsync (juce::FileBrowserComponent::openMode
                                             | juce::FileBrowserComponent::canSelectFiles,
                                         [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr)
                return;

            const auto clickFile = fc.getResult();

            if (! clickFile.existsAsFile())
                return;

            safe->pendingClick = clickFile;
            safe->patternChooser = std::make_shared<juce::FileChooser> (
                "Select the pattern WAV (cancel for click only)", juce::File(), "*.wav;*.aif;*.aiff");

            safe->patternChooser->launchAsync (juce::FileBrowserComponent::openMode
                                                   | juce::FileBrowserComponent::canSelectFiles,
                                               [safe] (const juce::FileChooser& patternFc)
            {
                if (safe == nullptr)
                    return;

                juce::String error;

                if (! safe->engine.addMetronomeStyle (safe->pendingName, safe->pendingClick,
                                                       patternFc.getResult(), error))
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                            "Could not add the style", error);
                    return;
                }

                safe->rebuildStyles();
            });
        });
    }), true);
}

void MetronomeView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("METRONOME", 24, 8, 200, 18, juce::Justification::centredLeft);

    static const char* labels[] { "STYLE", "CLICK", "PATTERN", "SPACING", "TEMPO",
                                  "CLICK VOLUME", "PATTERN VOLUME" };

    const int labelX = 24;
    const int top = 48;
    const int rowHeight = 44;

    g.setFont (uiFont (10.0f, true));

    for (int i = 0; i < 7; ++i)
    {
        g.setColour (SCol::dim);
        g.drawText (labels[i], labelX, top + i * rowHeight, 150, rowHeight,
                    juce::Justification::centredLeft);
    }
}

void MetronomeView::resized()
{
    const int labelX = 24;
    const int controlX = labelX + 160;
    const int controlW = juce::jmin (420, juce::jmax (200, getWidth() - controlX - 40));
    const int top = 48;
    const int rowHeight = 44;
    const int controlHeight = 28;

    styleBox.setBounds (controlX, top, controlW - 220, controlHeight);
    addStyle.setBounds (controlX + controlW - 212, top, 118, controlHeight);
    deleteStyle.setBounds (controlX + controlW - 88, top, 88, controlHeight);

    clickOn.setBounds (controlX, top + rowHeight, 120, controlHeight);
    patternOn.setBounds (controlX + 140, top + rowHeight, 160, controlHeight);

    spacing.setBounds (controlX, top + rowHeight * 2, 160, controlHeight);
    bpm.setBounds (controlX, top + rowHeight * 3, controlW, controlHeight);
    clickVolume.setBounds (controlX, top + rowHeight * 4, controlW, controlHeight);
    patternVolume.setBounds (controlX, top + rowHeight * 5, controlW, controlHeight);
}


//==============================================================================
MainComponent::MainComponent (Engine& e)
    : engine (e)
{
    engine.setMidiChannelFilter (AppConfig::get().midiChannelFilter);
    engine.setMidiTranspose (AppConfig::get().midiTranspose);
    engine.setVelocityCurve (AppConfig::get().velocityCurve);

    header.onTabSelected = [this] (int index) { setTab (index); };
    header.onPanic = [this] { engine.panic(); };
    addAndMakeVisible (header);

    graphView = std::make_unique<GraphView> (engine);
    graphView->onOpenEditor = [this] (int nodeId) { openPluginEditor (nodeId); };
    graphView->onRemoveNode = [this] (int nodeId)
    {
        closePluginEditor (nodeId);
        engine.removeNode (nodeId);
    };
    graphView->onRequestSettings = [this] { setTab (settings); };
    graphView->onAddDevice = [this] { openDeviceBrowser(); };
    graphView->onShowControls = [this] (int nodeId)
    {
        engine.setSelectedNode (nodeId);
        setTab (visual);
        visualView->bindToNode (nodeId);
    };
    addChildComponent (*graphView);

    mixView = std::make_unique<MixView> (engine);
    addChildComponent (*mixView);

    visualView = std::make_unique<VisualView> (engine);
    visualView->onOpenEditor = [this] (int nodeId) { openPluginEditor (nodeId); };
    visualView->onLayoutChanged = [this]
    {
        if (link == nullptr)
            return;

        link->bumpRevision();
        refreshAndroidLayout();
    };

    visualView->onPhoneLearned = [this] (const juce::String& id, int ch, int cc)
    {
        if (link == nullptr)
            return;

        // the layout changed (widget now has a CC), so push that first
        link->bumpRevision();
        refreshAndroidLayout();
        link->sendLearned (id, ch, cc);
    };
    addChildComponent (*visualView);

    metronomeView = std::make_unique<MetronomeView> (engine);
    addChildComponent (*metronomeView);

    settingsView = std::make_unique<SettingsView> (engine);
    settingsView->onSaveSession = [this] (bool saveAs) { saveSession (saveAs); };
    settingsView->onLoadSession = [this] { loadSession(); };
    settingsView->onNewSession = [this] { newSession(); };
    settingsView->onPluginOnTopChanged = [this]
    {
        const bool onTop = AppConfig::get().pluginWindowsOnTop;

        for (auto& entry : pluginWindows)
            entry.second->setAlwaysOnTop (onTop);
    };
    addChildComponent (*settingsView);

    engine.onGraphChanged = [this] { refreshAll(); };

    // MIDI Surface link (LINK-PROTOCOL v1)
    link = std::make_unique<AndroidLink>();
    {
        AndroidLink::Sink sink;
        juce::Component::SafePointer<MainComponent> safe (this);

        sink.buildLayout = [this]
        {
            // served from a cache built on the message thread: the link thread
            // must never walk the widget list
            const juce::ScopedLock lock (androidCacheLock);
            return androidLayoutCache;
        };
        sink.onSet = [safe] (const juce::String& id, float value)
        {
            juce::MessageManager::callAsync ([safe, id, value]
            {
                if (safe != nullptr)
                    safe->visualView->applyAndroidSet (id, value);
            });
        };
        sink.onLearn = [safe] (const juce::String& id)
        {
            juce::MessageManager::callAsync ([safe, id]
            {
                if (safe == nullptr)
                    return;

                if (! safe->visualView->beginAndroidLearn (id))
                {
                    juce::Logger::writeToLog ("[surface] link: cannot learn " + id);

                    if (safe->link != nullptr)
                        safe->link->send ("{\"type\":\"error\",\"code\":\"learn_failed\","
                                          "\"message\":\"That widget is not a plugin parameter\"}");
                }
            });
        };
        sink.onCc = [safe] (int channel, int cc, int value)
        {
            juce::MessageManager::callAsync ([safe, channel, cc, value]
            {
                if (safe != nullptr)
                    safe->engine.injectCc (channel, cc, value);
            });
        };

        link->start (std::move (sink));
    }

    refreshAndroidLayout();

    // diagnostic hook: SURFACE_OPEN_EDITOR=<nodeId|first> opens a plugin editor
    // a few seconds after launch, so the freeze can be reproduced from a log
    const auto openEditor = juce::SystemStats::getEnvironmentVariable ("SURFACE_OPEN_EDITOR", {});

    if (openEditor.isNotEmpty())
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        const int wanted = openEditor == "first" ? -1 : openEditor.getIntValue();

        juce::Timer::callAfterDelay (3000, [safe, wanted]
        {
            if (safe == nullptr)
                return;

            for (auto* node : safe->engine.getNodes())
            {
                if (dynamic_cast<PluginNode*> (node) == nullptr)
                    continue;

                if (wanted < 0 || node->getId() == wanted)
                {
                    juce::Logger::writeToLog ("[surface] auto-opening editor for node "
                                              + juce::String (node->getId()));
                    safe->openPluginEditor (node->getId());
                    return;
                }
            }
        });
    }

    if (engine.lastExitWasCrash() && engine.getAutosaveFile().existsAsFile())
    {
        juce::String error;

        if (engine.loadSession (engine.getAutosaveFile(), error))
            juce::Logger::writeToLog ("[surface] recovered autosaved rig");
        else
            juce::Logger::writeToLog ("[surface] autosave recovery failed: " + error);
    }
    else
    {
        // reopen whatever was saved last, so a saved rig is there on launch
        const juce::File lastSession (AppConfig::get().lastSessionFile);

        if (lastSession.existsAsFile())
        {
            juce::String error;

            if (engine.loadSession (lastSession, error))
            {
                sessionFile = lastSession;
                settingsView->setSessionFile (sessionFile);
                juce::Logger::writeToLog ("[surface] reopened " + lastSession.getFileName());
            }
            else
            {
                juce::Logger::writeToLog ("[surface] could not reopen last session: " + error);
            }
        }
    }

    restyleTree (*this);

    setTab (juce::jlimit (0, 4, AppConfig::get().lastTab));
    setWantsKeyboardFocus (true);
    startTimerHz (12);
    timerCallback();
}

MainComponent::~MainComponent()
{
    engine.onGraphChanged = nullptr;
    pluginWindows.clear();
}

void MainComponent::setTab (int index)
{
    currentTab = juce::jlimit (0, 4, index);
    AppConfig::get().lastTab = currentTab;

    if (deviceBrowser != nullptr)
        deviceBrowser->setVisible (false);

    graphView->setVisible (currentTab == wiring);
    mixView->setVisible (currentTab == mix);
    visualView->setVisible (currentTab == visual);
    metronomeView->setVisible (currentTab == metronome);
    settingsView->setVisible (currentTab == settings);

    header.setActiveTab (currentTab);

    if (currentTab == mix)
        mixView->rebuild();

    if (currentTab == metronome)
    {
        metronomeView->rebuildStyles();
        metronomeView->refresh();
    }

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

    refreshAndroidLayout();

    if (currentTab == visual)
        visualView->refresh();

    if (currentTab == settings)
        settingsView->refresh();
}

void MainComponent::refreshAndroidLayout()
{
    if (visualView == nullptr)
        return;

    const int revision = link != nullptr ? link->getRevision() : 1;
    const auto layout = visualView->buildAndroidLayout (revision);

    {
        const juce::ScopedLock lock (androidCacheLock);
        androidLayoutCache = layout;
    }

    if (link != nullptr && link->hasClient() && revision != lastSentRevision)
        androidLayoutPending = true;   // sent from the timer, at most 4 times a second
}

void MainComponent::flushAndroidLayout()
{
    if (! androidLayoutPending || link == nullptr || ! link->hasClient())
        return;

    const auto now = juce::Time::currentTimeMillis();

    if (now - lastLayoutSendMs < 250)
        return;

    lastLayoutSendMs = now;
    androidLayoutPending = false;
    lastSentRevision = link->getRevision();

    juce::String layout;

    {
        const juce::ScopedLock lock (androidCacheLock);
        layout = androidLayoutCache;
    }

    link->send (layout);
}

void MainComponent::openPluginEditor (int nodeId)
{
    auto pending = pluginWindows.find (nodeId);

    if (pending != pluginWindows.end())
    {
        if (pending->second != nullptr)
        {
            pending->second->setVisible (true);
            pending->second->toFront (true);
        }

        return;   // a window is either visible or already being built
    }

    // reserve the slot so a double-click cannot build two editors
    pluginWindows[nodeId] = nullptr;

    auto* node = engine.findNode (nodeId);
    auto* pluginNode = dynamic_cast<PluginNode*> (node);

    if (pluginNode == nullptr || pluginNode->getInstance() == nullptr)
    {
        pluginWindows.erase (nodeId);
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                "No editor", "This node has no plugin editor.");
        return;
    }

    // Build the editor after the click handler has returned. Several editors
    // create native child windows and wait on the message loop while doing so;
    // doing that inside a mouse callback is a classic freeze.
    juce::Component::SafePointer<MainComponent> safe (this);
    const auto name = pluginNode->getName();

    juce::MessageManager::callAsync ([safe, nodeId, name]
    {
        if (safe == nullptr)
            return;

        auto* nodeNow = safe->engine.findNode (nodeId);
        auto* pluginNow = dynamic_cast<PluginNode*> (nodeNow);

        if (pluginNow == nullptr || pluginNow->getInstance() == nullptr)
        {
            safe->pluginWindows.erase (nodeId);
            return;
        }

        juce::Logger::writeToLog ("[surface] creating editor for " + name);

        auto* editor = pluginNow->getInstance()->createEditorIfNeeded();

        if (editor == nullptr)
        {
            safe->pluginWindows.erase (nodeId);
            juce::Logger::writeToLog ("[surface] no editor for " + name);
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                    "No editor",
                                                    name + " does not provide a custom editor.");
            return;
        }

        juce::Logger::writeToLog ("[surface] editor created for " + name + " at "
                                  + juce::String (editor->getWidth()) + "x"
                                  + juce::String (editor->getHeight()));

        auto window = std::make_unique<PluginWindow> (name, editor,
                                                      AppConfig::get().fitPluginWindows);
        juce::Logger::writeToLog ("[surface] plugin window ready for " + name);
        window->setAlwaysOnTop (AppConfig::get().pluginWindowsOnTop);
        window->setVisible (true);
        safe->pluginWindows[nodeId] = std::move (window);
    });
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
    metronomeView->setBounds (content);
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
            // on Visual, Ctrl+D belongs to the widget, not the device
            if (currentTab == wiring)
            {
                engine.duplicateNode (engine.getSelectedNode());
                return true;
            }
        }

        if (code >= '1' && code <= '5')
        {
            setTab (code - '1');
            return true;
        }

        if (code == 'P' || code == 'p')
        {
            engine.panic();
            return true;
        }

        if (code == 'E' || code == 'e')
        {
            setTab (visual);
            visualView->setEditMode (! visualView->isEditing());
            return true;
        }
    }

    if (key.getTextCharacter() == ' ' && ! visualView->isEditing())
    {
        engine.setMetronomeOn (! engine.isMetronomeOn());
        return true;
    }

    if (key == juce::KeyPress::escapeKey && deviceBrowser != nullptr)
    {
        deviceBrowser->setVisible (false);
        return true;
    }

    if (currentTab == wiring)
        return graphView->keyPressed (key);

    if (currentTab == visual)
        return visualView->keyPressed (key);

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
                              AppConfig::get().lastSessionFile = file.getFullPathName();
                              AppConfig::get().save();
                              settingsView->setSessionFile (file);
                          });
}

void MainComponent::loadSession()
{
    auto chooser = std::make_shared<juce::FileChooser> ("Load session", engine.getAppDir(),
                                                        "*.surface;*.ivory");

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [this, chooser] (const juce::FileChooser& fc)
                          {
                              auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              // editors belong to the plugins being replaced: close
                              // them before loadSession destroys those processors
                              pluginWindows.clear();

                              juce::String error;

                              if (! engine.loadSession (file, error))
                              {
                                  juce::AlertWindow::showMessageBoxAsync (
                                      juce::MessageBoxIconType::WarningIcon, "Load failed", error);
                                  return;
                              }

                              sessionFile = file;
                              AppConfig::get().lastSessionFile = file.getFullPathName();
                              AppConfig::get().save();
                              settingsView->setSessionFile (file);
                              visualView->refresh();
                              refreshAll();

                              const auto warnings = engine.getLastLoadWarnings();

                              if (warnings.isNotEmpty())
                                  juce::AlertWindow::showMessageBoxAsync (
                                      juce::MessageBoxIconType::WarningIcon, "Some devices are missing",
                                      "These devices could not be loaded:\n\n" + warnings);
                          });
}

void MainComponent::newSession()
{
    pluginWindows.clear();
    engine.newSession();
    sessionFile = juce::File();
    settingsView->setSessionFile (sessionFile);
    visualView->resetWidgets();
    refreshAll();
    setTab (wiring);
}

void MainComponent::timerCallback()
{
    engine.checkDeviceRate();
    engine.pumpMidiEvents();
    engine.writeAutosaveIfDirty();

    juce::String status = engine.getAudioStatus() + "    "
                              + juce::String (engine.getKnownPluginCount()) + " devices";

    if (engine.isMetronomeOn())
        status += "    · Click " + engine.getMetronomeStyle() + "  "
                      + juce::String (engine.getBpm(), 0) + " BPM";

    // value sync for the phone (TCP only; USB CC is not available out of Windows)
    if (link != nullptr && link->hasClient() && visualView != nullptr)
        for (const auto& value : visualView->buildAndroidValues())
            if (link->send (value.line))
                visualView->markAndroidValueSent (value.id, value.value);

    // keep the cached layout's v fields current for the next pairing
    if (link != nullptr && link->hasClient())
    {
        refreshAndroidLayout();
        flushAndroidLayout();
    }

    header.setStatus (status);
}

} // namespace surface
