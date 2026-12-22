#include "UI.h"
#include "qrcodegen.hpp"

#if SURFACE_HAS_LOGO
 #include <BinaryData.h>
#endif

#include <algorithm>
#include <cmath>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

namespace surface
{

static const juce::String kDot = juce::String::fromUTF8 ("\xc2\xb7");
static const juce::String kBullet = juce::String::fromUTF8 ("\xe2\x80\xa2");

static const char* fineFaderNames[6] { "Off", "Quick", "Medium", "Smooth", "Smooth +", "Smooth ++" };

static double fineFaderAlpha (int mode, double dtMs) noexcept
{
    static const double tauMs[6] { 0.0, 45.0, 135.0, 380.0, 950.0, 2400.0 };
    const int m = juce::jlimit (0, 5, mode);
    if (m == 0) return 1.0;
    return 1.0 - std::exp (-juce::jlimit (4.0, 100.0, dtMs) / tauMs[m]);
}

static void drawSoftShadow (juce::Graphics& g, juce::Rectangle<float> bounds, float radius)
{
    for (int layer = 5; layer > 0; --layer)
    {
        g.setColour (juce::Colours::black.withAlpha (0.008f * (float) layer));
        g.fillRoundedRectangle (bounds.translated (0.0f, (float) layer * 0.7f),
                                radius + (float) layer * 0.5f);
    }
}

juce::Font uiFont (float size, bool bold)
{
    const float px = juce::jlimit (10.0f, 22.0f, size * 1.08f) * SCol::uiScale;
    juce::Font font { juce::FontOptions (px) };

#if SURFACE_HAS_LOGO
    static const juce::Typeface::Ptr lexendTypeface = []
    {
        int dataSize = 0;
        const char* data = BinaryData::getNamedResource ("LexendDeca_ttf", dataSize);

        if (data == nullptr || dataSize <= 0)
        {
            juce::Logger::writeToLog ("[surface] Lexend Deca font resource is missing");
            return juce::Typeface::Ptr();
        }

        auto typeface = juce::Typeface::createSystemTypefaceFor (data, (size_t) dataSize);

        if (typeface == nullptr)
            juce::Logger::writeToLog ("[surface] Lexend Deca font resource could not be loaded");

        return typeface;
    }();

    if (lexendTypeface != nullptr)
    {
        font = juce::Font { juce::FontOptions (px).withTypeface (lexendTypeface) };
        const auto preferredStyle = bold ? juce::String ("SemiBold") : juce::String ("Medium");
        juce::String availableStyle;
        for (const auto& style : font.getAvailableStyles())
            if (style.equalsIgnoreCase (preferredStyle))
                availableStyle = style;

        if (availableStyle.isNotEmpty())
            font.setTypefaceStyle (availableStyle);
        else
            font.setBold (bold);
    }
    else
#endif
    {
        font = juce::Font { juce::FontOptions ("Segoe UI Variable", px,
                                                bold ? juce::Font::bold : juce::Font::plain) };
    }

    return font;
}

//==============================================================================
namespace
{
juce::Drawable* bundledIcon (const juce::String& name)
{
    static std::map<juce::String, std::unique_ptr<juce::Drawable>> icons;
    const auto cacheKey = name + (Theme::isLight() ? ":light" : ":dark");
    const auto found = icons.find (cacheKey);
    if (found != icons.end())
        return found->second.get();

    const auto identifier = name.replaceCharacter ('-', '_') + "_svg";
    // JUCE binary data drops dashes from resource names (nav-visual.svg -> navvisual_svg)
    const juce::String compact = name.toLowerCase().replace ("-", "").replace ("_", "") + "_svg";
    const juce::String candidates[] { compact, identifier, "icons_" + identifier, "assets_icons_" + identifier };
    std::unique_ptr<juce::Drawable> icon;

    for (const auto& resourceName : candidates)
    {
        int dataSize = 0;
        const char* data = BinaryData::getNamedResource (resourceName.toRawUTF8(), dataSize);

        if (data == nullptr || dataSize <= 0)
            continue;

        auto svgText = juce::String::fromUTF8 (data, dataSize);
        const auto neutralLine = Theme::isLight() ? SCol::text.toDisplayString (false)
                                                  : juce::String ("D8E0EA");
        for (const auto* mutedHex : { "#1F2937", "#475569", "#6B7280" })
            svgText = svgText.replace (mutedHex, "#" + neutralLine);

        auto xml = juce::XmlDocument::parse (svgText);
        if (xml != nullptr)
            icon = juce::Drawable::createFromSVG (*xml);

        if (icon == nullptr)
            juce::Logger::writeToLog ("[surface] SVG resource failed to parse: " + resourceName);

        break;
    }

    if (icon == nullptr)
        juce::Logger::writeToLog ("[surface] SVG icon resource is missing: " + identifier);

    return icons.emplace (cacheKey, std::move (icon)).first->second.get();
}

void drawBundledIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> bounds)
{
    if (auto* icon = bundledIcon (name))
    {
        icon->drawWithin (g, bounds, juce::RectanglePlacement::centred
                                       | juce::RectanglePlacement::onlyReduceInSize, 1.0f);
        return;
    }

    const auto fallback = bounds.reduced (3.0f);
    g.setColour (SCol::muted);
    g.drawRoundedRectangle (fallback, juce::jmin (4.0f, fallback.getHeight() * 0.25f), 1.5f);
    g.drawLine (fallback.getX() + 4.0f, fallback.getCentreY(),
                fallback.getRight() - 4.0f, fallback.getCentreY(), 1.5f);
}

void drawAppMark (juce::Graphics& g, juce::Rectangle<float> bounds)
{
#if SURFACE_HAS_LOGO
    static const juce::Image image = []
    {
        int dataSize = 0;
        const char* data = BinaryData::getNamedResource ("surfacemark_png", dataSize);
        if (data == nullptr || dataSize <= 0)
        {
            juce::Logger::writeToLog ("[surface] app mark image resource is missing");
            return juce::Image();
        }

        return juce::ImageCache::getFromMemory (data, dataSize);
    }();

    if (image.isValid())
    {
        g.drawImageWithin (image, juce::roundToInt (bounds.getX()), juce::roundToInt (bounds.getY()),
                           juce::roundToInt (bounds.getWidth()), juce::roundToInt (bounds.getHeight()),
                           juce::RectanglePlacement::centred);
        return;
    }
#endif
    drawBundledIcon (g, "nav-visual", bounds);
}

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

// fades a page in over a few frames; bounds are never touched (the window may
// be resized while the fade runs)
class PageFade : public juce::Timer
{
public:
    PageFade (juce::Component* c, int ms) : comp (c), duration (ms)
    {
        if (comp != nullptr)
        {
            comp->setAlpha (0.0f);
            startMs = juce::Time::getMillisecondCounterHiRes();
            startTimerHz (60);
        }
        else
        {
            delete this;
        }
    }

    void timerCallback() override
    {
        const double t = duration > 0 ? (juce::Time::getMillisecondCounterHiRes() - startMs) / (double) duration : 1.0;

        if (comp == nullptr || t >= 1.0)
        {
            if (comp != nullptr)
                comp->setAlpha (1.0f);

            stopTimer();
            delete this;
            return;
        }

        comp->setAlpha ((float) juce::jlimit (0.0, 1.0, t));
    }

private:
    juce::Component::SafePointer<juce::Component> comp;
    int duration = 120;
    double startMs = 0.0;
};

const AccentPreset& getAccentPreset (int index)
{
    return accentPresets[juce::jlimit (0, numAccentPresets - 1, index)];
}

void applyTheme (bool lightMode)
{
    Theme::load();
    Theme::setLight (lightMode);

    // the redesign is a fixed 1280 x 800 layout that scales as a whole, so the
    // old density multiplier is pinned to 1
    SCol::uiScale = 1.0f;

    SCol::background = Theme::colour (Theme::Background);
    SCol::surface = Theme::colour (Theme::Surface);
    SCol::border = Theme::colour (Theme::Border);
    SCol::primary = Theme::colour (Theme::Primary);
    SCol::secondary = Theme::colour (Theme::Secondary);
    SCol::tertiary = Theme::colour (Theme::Tertiary);
    SCol::muted = Theme::colour (Theme::Muted);
    SCol::success = Theme::colour (Theme::Success);
    SCol::danger = Theme::colour (Theme::Danger);

    SCol::text = Theme::colour (Theme::Text);
    SCol::bg = SCol::background;
    // the shell panels sit between the page background and the raised controls
    SCol::panel = lightMode ? SCol::surface
                            : SCol::background.interpolatedWith (SCol::surface, 0.22f);
    SCol::panelAlt = SCol::surface;
    SCol::line = SCol::border;
    SCol::dim = SCol::muted;
    SCol::accent = SCol::primary;
    SCol::accentDim = SCol::primary.darker (0.35f);
    SCol::warn = SCol::danger;
    SCol::mute = SCol::danger;
    SCol::solo = SCol::tertiary;
    SCol::panic = SCol::danger;
    SCol::panicPressed = SCol::danger.darker (0.25f);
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
                button->setColour (juce::TextButton::buttonColourId, SCol::surface);

            if (! button->getProperties().contains ("customOn"))
                button->setColour (juce::TextButton::buttonOnColourId, SCol::primary);

            button->setColour (juce::TextButton::textColourOffId, SCol::text);
            const bool softOn = button->getProperties().contains ("softOn");
            if (softOn)
                button->setColour (juce::TextButton::buttonOnColourId, SCol::primary.withAlpha (0.14f));
            button->setColour (juce::TextButton::textColourOnId, softOn ? SCol::primary
                : (Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013)));
            button->setColour (juce::ToggleButton::textColourId, SCol::text);
            button->setColour (juce::ToggleButton::tickColourId, SCol::primary);
        }
        else if (auto* box = dynamic_cast<juce::ComboBox*> (child))
        {
            box->setColour (juce::ComboBox::backgroundColourId, SCol::surface);
            box->setColour (juce::ComboBox::outlineColourId, SCol::border);
            box->setColour (juce::ComboBox::textColourId, SCol::text);
            box->setColour (juce::ComboBox::arrowColourId, SCol::muted);
        }
        else if (auto* editor = dynamic_cast<juce::TextEditor*> (child))
        {
            editor->setColour (juce::TextEditor::backgroundColourId, SCol::surface);
            editor->setColour (juce::TextEditor::textColourId, SCol::text);
            editor->setColour (juce::TextEditor::outlineColourId, SCol::border);
            editor->setColour (juce::TextEditor::focusedOutlineColourId, SCol::primary);
            editor->setColour (juce::TextEditor::highlightColourId, SCol::primary.withAlpha (0.3f));
        }
        else if (auto* list = dynamic_cast<juce::ListBox*> (child))
        {
            list->setColour (juce::ListBox::backgroundColourId, SCol::panel);
            list->setColour (juce::ListBox::outlineColourId, SCol::border);
            list->setColour (juce::ListBox::textColourId, SCol::text);
        }
        else if (auto* keys = dynamic_cast<juce::MidiKeyboardComponent*> (child))
        {
            keys->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, SCol::surface);
            keys->setColour (juce::MidiKeyboardComponent::blackNoteColourId, Theme::isLight() ? juce::Colour (0xff18222d) : juce::Colour (0xff050709));
            keys->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, SCol::border);
            keys->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, SCol::primary);
            keys->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId,
                             SCol::primary.withAlpha (0.25f));
        }
        else if (auto* slider = dynamic_cast<juce::Slider*> (child))
        {
            if (! child->getProperties().contains ("keepColour"))
            {
                slider->setColour (juce::Slider::trackColourId, SCol::primary);
                slider->setColour (juce::Slider::backgroundColourId, SCol::secondary);
                slider->setColour (juce::Slider::thumbColourId, SCol::text);
                slider->setColour (juce::Slider::rotarySliderFillColourId, SCol::primary);
                slider->setColour (juce::Slider::rotarySliderOutlineColourId, SCol::secondary);
            }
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

    zoom = (float) file.getDoubleValue ("uiZoom", 1.0);
    accent = file.getIntValue ("accent", 0);
    scanAtStartup = file.getBoolValue ("scanAtStartup", false);
    rememberWindow = file.getBoolValue ("rememberWindow", true);
    midiChannelFilter = file.getIntValue ("midiChannelFilter", 0);
    midiTranspose = file.getIntValue ("midiTranspose", 0);
    velocityCurve = file.getIntValue ("velocityCurve", 0);
    lightMode = file.getBoolValue ("lightMode", false);
    density = 1;
    pluginWindowsOnTop = file.getBoolValue ("pluginOnTop", false);
    mainWindowOnTop = file.getBoolValue ("mainWindowOnTop", false);
    fitPluginWindows = file.getBoolValue ("fitPluginWindows", true);
    sensitivity = file.getIntValue ("sensitivity", 1);
    autoEnableMidiInputs = file.getBoolValue ("autoEnableMidiInputs", true);
    lastTab = file.getIntValue ("lastTab", 0);
    lastSessionFile = file.getValue ("lastSessionFile", {});
    animationsOn = file.getBoolValue ("animationsOn", true);
    performanceMode = file.getBoolValue ("performanceMode", false);
    fineFaders = juce::jlimit (0, 5, file.getIntValue ("fineFaders", 0));
    rhythmStylePath = file.getValue ("rhythmStylePath", {});
    rhythmFadersOpen = file.getBoolValue ("rhythmFadersOpen", false);
    rhythmReverbPreset = juce::jlimit (0, 12, file.getIntValue ("rhythmReverbPreset", 3));
    showHoverHints = file.getBoolValue ("showHoverHints", true);
    welcomeSeen = file.getBoolValue ("welcomeSeen", false);
    keyboardVisible = file.getBoolValue ("showKeyboard", true);
    sidebarCollapsed = file.getBoolValue ("sidebarCollapsed", false);
    followClock = file.getBoolValue ("followClock", false);
    sendClock = file.getBoolValue ("sendClock", false);
    countInBars = file.getIntValue ("countInBars", 0);
    favouritePlugins = file.getValue ("favouritePlugins", {});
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
    file.setValue ("mainWindowOnTop", mainWindowOnTop);
    file.setValue ("fitPluginWindows", fitPluginWindows);
    file.setValue ("sensitivity", sensitivity);
    file.setValue ("autoEnableMidiInputs", autoEnableMidiInputs);
    file.setValue ("lastTab", lastTab);
    file.setValue ("lastSessionFile", lastSessionFile);
    file.setValue ("animationsOn", animationsOn);
    file.setValue ("performanceMode", performanceMode);
    file.setValue ("fineFaders", fineFaders);
    file.setValue ("rhythmStylePath", rhythmStylePath);
    file.setValue ("rhythmFadersOpen", rhythmFadersOpen);
    file.setValue ("rhythmReverbPreset", rhythmReverbPreset);
    file.setValue ("showHoverHints", showHoverHints);
    file.setValue ("welcomeSeen", welcomeSeen);
    file.setValue ("keyboardVisible", keyboardVisible);
    file.setValue ("showKeyboard", keyboardVisible);
    file.setValue ("sidebarCollapsed", sidebarCollapsed);
    file.setValue ("followClock", followClock);
    file.setValue ("sendClock", sendClock);
    file.setValue ("countInBars", countInBars);
    file.setValue ("favouritePlugins", favouritePlugins);
    file.saveIfNeeded();
}

juce::String& pendingOpenFile()
{
    static juce::String file;
    return file;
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
        g.drawRect (glyph.reduced (2.0f).translated (-2.0f, 2.0f), 1.2f);
        g.drawRect (glyph.reduced (2.0f).translated (2.0f, -2.0f), 1.2f);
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

    setColour (juce::TextButton::buttonColourId, SCol::surface);
    setColour (juce::TextButton::buttonOnColourId,
               Theme::isLight() ? SCol::primary : SCol::primary.darker (0.22f));
    setColour (juce::TextButton::textColourOffId, SCol::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);

    setColour (juce::Label::textColourId, SCol::text);
    setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);

    setColour (juce::ComboBox::backgroundColourId, SCol::surface);
    setColour (juce::ComboBox::outlineColourId, SCol::border);
    setColour (juce::ComboBox::textColourId, SCol::text);
    setColour (juce::ComboBox::arrowColourId, SCol::muted);
    setColour (juce::ComboBox::buttonColourId, SCol::surface);
    setColour (juce::ComboBox::focusedOutlineColourId, SCol::primary);

    setColour (juce::PopupMenu::backgroundColourId, SCol::panel);
    setColour (juce::PopupMenu::textColourId, SCol::text);
    setColour (juce::PopupMenu::headerTextColourId, SCol::muted);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, SCol::primary.withAlpha (0.18f));
    setColour (juce::PopupMenu::highlightedTextColourId, SCol::text);

    setColour (juce::TextEditor::backgroundColourId, SCol::surface);
    setColour (juce::TextEditor::textColourId, SCol::text);
    setColour (juce::TextEditor::outlineColourId, SCol::border);
    setColour (juce::TextEditor::focusedOutlineColourId, SCol::primary);
    setColour (juce::TextEditor::highlightColourId, SCol::primary.withAlpha (0.3f));
    setColour (juce::TextEditor::highlightedTextColourId, SCol::text);
    setColour (juce::CaretComponent::caretColourId, SCol::text);

    setColour (juce::Slider::textBoxTextColourId, SCol::text);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::thumbColourId, SCol::text);
    setColour (juce::Slider::trackColourId, SCol::primary);
    setColour (juce::Slider::backgroundColourId, SCol::secondary);
    setColour (juce::Slider::rotarySliderFillColourId, SCol::primary);
    setColour (juce::Slider::rotarySliderOutlineColourId, SCol::secondary);

    setColour (juce::ListBox::backgroundColourId, SCol::panel);
    setColour (juce::ListBox::textColourId, SCol::text);
    setColour (juce::ListBox::outlineColourId, SCol::border);

    setColour (juce::ScrollBar::thumbColourId, SCol::secondary);
    setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);

    setColour (juce::ToggleButton::textColourId, SCol::text);
    setColour (juce::ToggleButton::tickColourId, SCol::primary);
    setColour (juce::ToggleButton::tickDisabledColourId, SCol::secondary);

    setColour (juce::AlertWindow::backgroundColourId, SCol::panel);
    setColour (juce::AlertWindow::textColourId, SCol::text);
    setColour (juce::AlertWindow::outlineColourId, SCol::border);
}

juce::Font SurfaceLookAndFeel::getTextButtonFont (juce::TextButton&, int height)
{
    return uiFont (juce::jmin (12.5f, (float) height * 0.5f), true);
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
                                               const juce::Colour&,
                                               bool shouldDrawButtonAsHighlighted,
                                               bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);

    if (bounds.isEmpty())
        return;

    const bool on = button.getToggleState();
    auto fill = on ? button.findColour (juce::TextButton::buttonOnColourId)
                   : button.findColour (juce::TextButton::buttonColourId);

    if (! on)
    {
        if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter (0.09f);

        if (shouldDrawButtonAsDown)
            fill = fill.darker (0.10f);
    }

    const float radius = juce::jmin (8.0f, bounds.getHeight() * 0.5f);
    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

}

void SurfaceLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                         bool, bool)
{
    const bool on = button.getToggleState();
    const auto onColour = button.findColour (juce::TextButton::textColourOnId);
    const auto text = button.getButtonText().trim().toLowerCase();
    juce::String iconName;

    if (text.contains ("scan"))                         iconName = "rescan";
    else if (text == "save")                            iconName = "save";
    else if (text.startsWith ("save as"))               iconName = "save-as";
    else if (text == "open" || text.startsWith ("load")) iconName = "open";
    else if (text.contains ("delete"))                  iconName = "delete";
    else if (text.contains ("duplicate"))               iconName = "duplicate";
    else if (text.contains ("learn"))                   iconName = "learn";
    else if (text.contains ("panic"))                   iconName = "panic";
    else if (text.contains ("colour") || text.contains ("color")) iconName = "colour";
    else if (text.contains ("inspector"))               iconName = "inspector";
    else if (text == "stop")                             iconName = "stop";
    else if (text == "play" || text == "start")         iconName = "play";
    else if (text == "edit" || text == "done")         iconName = text == "done" ? "done" : "edit";
    else if (text.contains ("tap"))                     iconName = "tap";
    else if (text.startsWith ("+"))                     iconName = "add";
    else if (text.contains ("remove") || text.contains ("clear")) iconName = "remove";

    const bool iconOnly = (bool) button.getProperties().getWithDefault ("iconOnly", false);

    if (iconOnly && iconName.isNotEmpty())
    {
        const int iconSize = juce::jmax (12, juce::jmin (20, button.getHeight() - 14));
        drawBundledIcon (g, iconName, button.getLocalBounds().toFloat().withSizeKeepingCentre (
            (float) iconSize, (float) iconSize));
        return;
    }

    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (on ? onColour : button.findColour (juce::TextButton::textColourOffId));

    auto textBounds = button.getLocalBounds().reduced (6, 0);

    if (iconName.isNotEmpty())
    {
        const int iconSize = juce::jmin (16, button.getHeight() - 8);

        if (button.getWidth() < 68)
        {
            drawBundledIcon (g, iconName, button.getLocalBounds().toFloat().withSizeKeepingCentre (
                (float) iconSize, (float) iconSize));
            return;
        }

        drawBundledIcon (g, iconName, { (float) textBounds.getX() + 1.0f,
                                       (float) textBounds.getCentreY() - iconSize * 0.5f,
                                       (float) iconSize, (float) iconSize });
        textBounds.removeFromLeft (iconSize + 6);
    }

    g.drawFittedText (button.getButtonText(), textBounds,
                      juce::Justification::centred, 1);
}

void SurfaceLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    juce::ignoreUnused (minSliderPos, maxSliderPos);

    const bool vertical = (style == juce::Slider::LinearVertical
                           || style == juce::Slider::LinearBarVertical);

    const auto fillColour = slider.findColour (juce::Slider::trackColourId);
    const auto trackColour = slider.findColour (juce::Slider::backgroundColourId);

    if (vertical)
    {
        // wide liquid tank, the same style as the performance faders: no handle
        const float pad = 6.0f;
        const float tankW = juce::jmax (8.0f, (float) width - pad * 2.0f);
        const auto tank = juce::Rectangle<float> ((float) x + pad, (float) y + 2.0f,
                                                  tankW, juce::jmax (1.0f, (float) height - 4.0f));
        const double range = slider.getMaximum() - slider.getMinimum();
        const float v = range > 1.0e-9 ? (float) juce::jlimit (0.0, 1.0, (slider.getValue() - slider.getMinimum()) / range) : 0.0f;

        g.setColour (trackColour);
        g.fillRoundedRectangle (tank, juce::jmin (8.0f, tankW * 0.5f));

        if (v > 0.001f)
        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path clip;
            clip.addRoundedRectangle (tank, juce::jmin (8.0f, tankW * 0.5f));
            g.reduceClipRegion (clip);
            g.setColour (fillColour);
            g.fillRect (juce::Rectangle<float> (tank.getX(), tank.getBottom() - v * tank.getHeight(),
                                                tank.getWidth(), v * tank.getHeight()));

            const int fineGlow = (int) slider.getProperties().getWithDefault ("fineGlow", 0);
            if (fineGlow >= 3)
            {
                const double speed = fineGlow == 3 ? 1.0 : (fineGlow == 4 ? 0.55 : 0.32);
                const double phase = juce::Time::getMillisecondCounterHiRes() * 0.001 * 4.6 * speed;
                const float pulse = 0.55f + 0.45f * (float) std::sin (phase * 1.7);
                const float levelY = tank.getBottom() - v * tank.getHeight();
                g.setColour (fillColour.brighter (0.55f).withAlpha (0.26f + 0.34f * pulse));
                g.fillRoundedRectangle (tank.getX() + 1.0f, levelY - 3.0f,
                                        tank.getWidth() - 2.0f, 6.0f, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.20f + 0.24f * pulse));
                g.fillRoundedRectangle (tank.getX() + tank.getWidth() * 0.24f, levelY + 2.0f,
                                        tank.getWidth() * 0.22f, 2.0f, 1.0f);
            }
        }

        const int fineModeProp = (int) slider.getProperties().getWithDefault ("fineMode", 0);
        if (fineModeProp >= 3)
        {
            const double tx = (double) slider.getProperties().getWithDefault ("fineTouchX", -10000.0);
            const double ty = (double) slider.getProperties().getWithDefault ("fineTouchY", -10000.0);
            const double tms = (double) slider.getProperties().getWithDefault ("fineTouchMs", -100000.0);
            const double nowMs = juce::Time::getMillisecondCounterHiRes();
            const double ageMs = nowMs - tms;
            if (tx > -9000.0 && ty > -9000.0 && tms > 0.0 && ageMs >= 0.0 && ageMs < 520.0)
            {
                const float fade = 1.0f - (float) (ageMs / 520.0);
                const float cx = (float) x + (float) tx;
                const float cy = (float) y + (float) ty;
                const float cycle = (float) std::fmod (ageMs, 620.0) / 620.0f;
                const float r = 7.0f + 18.0f * cycle;
                g.setColour (fillColour.brighter (0.4f).withAlpha (0.20f * fade));
                g.fillEllipse (cx - r * 0.75f, cy - r * 0.75f, r * 1.5f, r * 1.5f);
                g.setColour (fillColour.brighter (0.55f).withAlpha (0.80f * fade));
                g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.65f * fade));
                g.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
            }
        }
    }
    else
    {
        const float cy = (float) y + (float) height * 0.5f;
        const float left = (float) x + 6.0f;
        const float right = (float) x + (float) width - 6.0f;
        const auto track = juce::Rectangle<float> (left, cy - 3.0f, juce::jmax (1.0f, right - left), 6.0f);

        g.setColour (trackColour);
        g.fillRoundedRectangle (track, 3.0f);

        const float filledWidth = juce::jlimit (0.0f, track.getWidth(), sliderPos - left);

        if (filledWidth > 0.5f)
        {
            g.setColour (fillColour);
            g.fillRoundedRectangle (track.withWidth (filledWidth), 3.0f);
        }

        g.setColour (SCol::text);
        g.fillRoundedRectangle (sliderPos - 7.0f, cy - 7.37f, 14.0f, 14.0f, 3.0f);
    }
}

void SurfaceLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto circle = juce::Rectangle<float> (bounds.getCentreX() - size * 0.5f,
                                                bounds.getCentreY() - size * 0.5f, size, size);
    const auto body = circle.reduced (2.0f);

    g.setColour (SCol::surface);
    g.fillEllipse (body);
    g.setColour (SCol::secondary);
    g.drawEllipse (body, 2.0f);

    const float radius = body.getWidth() * 0.5f;

    juce::Path value;
    value.addCentredArc (body.getCentreX(), body.getCentreY(), radius, radius, 0.0f,
                         rotaryStartAngle, rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle),
                         true);
    g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

void SurfaceLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                       int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);

    g.setColour (SCol::surface);
    g.fillRoundedRectangle (bounds, 8.0f);

    if (box.hasKeyboardFocus (true))
    {
        g.setColour (SCol::primary.withAlpha (0.28f));
        g.fillRoundedRectangle (bounds.expanded (3.0f), 10.0f);
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (bounds, 8.0f);
    }

    juce::Path chevron;
    const auto cx = (float) width - 14.0f;
    const auto cy = (float) height * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.0f);
    chevron.lineTo (cx, cy + 2.0f);
    chevron.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (isButtonDown ? SCol::text : SCol::muted);
    g.strokePath (chevron, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void SurfaceLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    juce::ignoreUnused (width, height);
    g.fillAll (SCol::surface);
}

void SurfaceLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                           bool shouldDrawButtonAsHighlighted, bool)
{
    auto bounds = button.getLocalBounds();
    const bool on = button.getToggleState();
    const float h = juce::jmin (20.0f, (float) bounds.getHeight());
    const float w = 36.0f;
    const auto pill = juce::Rectangle<float> ((float) bounds.getRight() - w,
                                              (float) bounds.getCentreY() - h * 0.5f, w, h);

    g.setFont (uiFont (12.0f));
    g.setColour (on ? SCol::text : (shouldDrawButtonAsHighlighted ? SCol::text : SCol::muted));
    g.drawText (button.getButtonText(), bounds.withTrimmedRight ((int) w + 8),
                juce::Justification::centredLeft, true);

    g.setColour (on ? SCol::primary : SCol::secondary);
    g.fillRoundedRectangle (pill, h * 0.5f);

    const float d = h - 4.0f;
    const float knobX = on ? pill.getRight() - d - 2.0f : pill.getX() + 2.0f;
    g.setColour (on ? (Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013)) : SCol::muted);
    g.fillEllipse (knobX, pill.getY() + 2.0f, d, d);
}

void SurfaceLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y,
                                        int width, int height, bool isScrollbarVertical,
                                        int thumbStartPosition, int thumbSize,
                                        bool isMouseOver, bool isMouseDown)
{
    juce::ignoreUnused (isScrollbarVertical);

    if (thumbSize <= 0)
        return;

    g.setColour ((isMouseOver || isMouseDown) ? SCol::muted : SCol::secondary);

    if (isScrollbarVertical)
        g.fillRoundedRectangle ((float) x + 2.0f, (float) thumbStartPosition, (float) width - 4.0f, (float) thumbSize, 3.0f);
    else
        g.fillRoundedRectangle ((float) thumbStartPosition, (float) y + 2.0f, (float) thumbSize, (float) height - 4.0f, 3.0f);
}
//==============================================================================
HeaderBar::HeaderBar()
{
    auto findHost = [this]() -> WindowHost*
    {
        for (auto* component = getTopLevelComponent(); component != nullptr;
             component = component->getParentComponent())
        {
            if (auto* host = dynamic_cast<WindowHost*> (component))
                return host;
        }

        for (juce::Component* component = this; component != nullptr;
             component = component->getParentComponent())
        {
            if (auto* host = dynamic_cast<WindowHost*> (component))
                return host;
        }

        return nullptr;
    };

    minimiseButton.onClick = [findHost]
    {
        if (auto* host = findHost())
            host->minimiseWindow();
    };
    maximiseButton.onClick = [findHost]
    {
        if (auto* host = findHost()) { host->toggleMaximise(); return; }
    };
    closeButton.onClick = [findHost]
    {
        if (auto* host = findHost()) { host->closeWindow(); return; }
        if (auto* dw = dynamic_cast<juce::DocumentWindow*> (juce::TopLevelWindow::getActiveTopLevelWindow()))
            dw->closeButtonPressed();
        else if (auto* app = juce::JUCEApplication::getInstance())
            app->systemRequestedQuit();
    };

    performanceButton.setClickingTogglesState (true);
    performanceButton.getProperties().set ("keepColour", true);
    performanceButton.getProperties().set ("customOn", true);
    performanceButton.setTooltip ("Surface Performance Mode: prioritises Surface and reduces background UI, repaint, link and plugin-polling work. Audio keeps using ASIO.");
    performanceButton.onClick = [this]
    {
        if (onPerformanceMode)
            onPerformanceMode (performanceButton.getToggleState());
    };
    addAndMakeVisible (performanceButton);

    addAndMakeVisible (minimiseButton);
    addAndMakeVisible (maximiseButton);
    addAndMakeVisible (closeButton);
}

void HeaderBar::setPerformanceMode (bool enabled)
{
    performanceMode = enabled;
    performanceButton.setToggleState (enabled, juce::dontSendNotification);
    performanceButton.setButtonText (enabled ? "Performance: On" : "Performance");
    performanceButton.setColour (juce::TextButton::buttonColourId, SCol::panelAlt);
    performanceButton.setColour (juce::TextButton::buttonOnColourId, SCol::primary);
    performanceButton.setColour (juce::TextButton::textColourOffId, SCol::text);
    performanceButton.setColour (juce::TextButton::textColourOnId,
                                 Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013));
}

void HeaderBar::setNativeWindowControls (bool nativeControls)
{
    nativeWindowControls = nativeControls;
    for (auto* button : { &minimiseButton, &maximiseButton, &closeButton })
        button->setVisible (! nativeControls);
    resized();
}

void HeaderBar::setRigTitle (const juce::String& title)
{
    rigTitle = title;

    if (rigTitle.isEmpty())
        rigTitle = "Untitled";

    repaint();
}

juce::Rectangle<int> HeaderBar::menuBounds (int index) const
{
    static const int widths[4] { 48, 48, 48, 48 };
    int x = 190;
    for (int i = 0; i < index; ++i)
        x += widths[i] + 10;
    return { x, 0, widths[index], getHeight() };
}

void HeaderBar::paint (juce::Graphics& g)
{
    static bool logged = false; if (! logged) { logged = true; juce::Logger::writeToLog ("[surface] diag: HeaderBar::paint panel=" + SCol::panel.toString() + " bounds=" + getBounds().toString()); }
    g.fillAll (SCol::panel);

    g.setColour (SCol::text);
    g.setFont (uiFont (14.0f, true));
    drawAppMark (g, { 14.0f, (float) getHeight() * 0.5f - 12.0f, 24.0f, 24.0f });
    g.setColour (SCol::text);
    g.drawText ("SURFACE", 48, 0, 132, getHeight(), juce::Justification::centredLeft);

    static const char* names[4] { "File", "Edit", "View", "Help" };
    g.setFont (uiFont (13.5f));
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (i == hoverMenu ? SCol::text : SCol::muted);
        g.drawText (names[i], menuBounds (i), juce::Justification::centredLeft);
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (13.0f));
    g.drawText (rigTitle, 580, 0, juce::jmax (100, getWidth() - 580 - 180), getHeight(), juce::Justification::centred);
}

void HeaderBar::resized()
{
    performanceButton.setBounds (426, 5, 146, juce::jmax (22, getHeight() - 10));

    if (nativeWindowControls)
    {
        minimiseButton.setBounds (0, 0, 0, 0);
        maximiseButton.setBounds (0, 0, 0, 0);
        closeButton.setBounds (0, 0, 0, 0);
        return;
    }

    int buttonX = getWidth() - 3 * 42;

    for (auto* button : { &minimiseButton, &maximiseButton, &closeButton })
    {
        button->setBounds (buttonX, 0, 42, getHeight());
        buttonX += 42;
    }
}

void HeaderBar::mouseMove (const juce::MouseEvent& e)
{
    int found = -1;

    for (int i = 0; i < 4; ++i)
        if (menuBounds (i).contains (e.getPosition()))
            found = i;

    if (found != hoverMenu)
    {
        hoverMenu = found;
        repaint();
    }

    static const char* hints[] { "File menu", "Edit menu", "View menu", "Help menu" };
    setTooltip (juce::isPositiveAndBelow (found, 4) ? juce::String (hints[found]) : juce::String());
}

void HeaderBar::mouseExit (const juce::MouseEvent&)
{
    if (hoverMenu != -1)
    {
        hoverMenu = -1;
        repaint();
    }
    setTooltip ({});
}

void HeaderBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;

    for (int i = 0; i < 4; ++i)
    {
        if (menuBounds (i).contains (e.getPosition()))
        {
            if (onMenu)
                onMenu (i);

            return;
        }
    }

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

//==============================================================================
NavSidebar::NavSidebar()
{
    setOpaque (true);
}

juce::Rectangle<int> NavSidebar::itemBounds (int i) const
{
    return { collapsed ? 6 : 8, 46 + i * 44, getWidth() - (collapsed ? 12 : 16), 40 };
}

juce::Rectangle<int> NavSidebar::toggleBounds() const
{
    return { collapsed ? 6 : 8, getHeight() - 46, getWidth() - (collapsed ? 12 : 16), 36 };
}

static void drawNavIcon (juce::Graphics& g, int i, juce::Rectangle<float> r, juce::Colour c)
{
    juce::ignoreUnused (c);
    static const char* names[] { "nav-wiring", "nav-visual", "nav-mix", "nav-rhythm", "nav-settings" };
    if (juce::isPositiveAndBelow (i, 5))
        drawBundledIcon (g, names[i], r);
}

void NavSidebar::paint (juce::Graphics& g)
{
    g.fillAll (SCol::panel);

    static const char* names[5] { "Wiring", "Visual", "Mix", "Rhythm", "Settings" };

    for (int i = 0; i < 5; ++i)
    {
        const auto r = itemBounds (i);
        const bool sel = (i == selected);
        const bool hot = (i == hover && ! sel);

        if (sel)
        {
            // Filled accent tint, no outline: makes the current section obvious
            // even when surface and panel are both white.
            g.setColour (SCol::primary.withAlpha (Theme::isLight() ? 0.18f : 0.24f));
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
        }
        else if (hot)
        {
            g.setColour (SCol::text.withAlpha (0.06f));
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
        }

        const auto icon = collapsed ? juce::Rectangle<float> ((float) r.getCentreX() - 12.99f, (float) r.getCentreY() - 12.0f, 26.0f, 24.0f)
                                     : juce::Rectangle<float> ((float) r.getX() + 8.0f, (float) r.getCentreY() - 12.0f, 24.0f, 24.0f);
        drawNavIcon (g, i,
                     icon.translated (i == 0 && collapsed ? -0.01f : 0.0f, 0.0f),
                     sel ? SCol::primary : (hot ? SCol::text : SCol::muted));

        if (! collapsed)
        {
            g.setColour (SCol::text);
            g.setFont (uiFont (13.0f, sel));
            g.drawText (names[i], r.getX() + 42, r.getY(), r.getWidth() - 48, r.getHeight(),
                        juce::Justification::centredLeft);
        }
    }

    if (! collapsed)
    {
        const auto bounds = phoneBounds().toFloat();
        drawSoftShadow (g, bounds, 10.0f);
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (bounds, 10.0f);
        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("Phone controller", bounds.getX() + 12.0f, bounds.getY() + 6.0f,
                    bounds.getWidth() - 24.0f, 19.0f, juce::Justification::centredLeft);
        g.setColour (phoneConnected ? SCol::success : SCol::muted);
        g.fillEllipse (bounds.getX() + 12.0f, bounds.getY() + 34.0f, 8.0f, 8.0f);
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText (phoneConnected ? "Connected" : "Not connected",
                    bounds.getX() + 26.0f, bounds.getY() + 28.0f,
                    bounds.getWidth() - 36.0f, 20.0f, juce::Justification::centredLeft);

        const auto devicesArea = midiDevicesBounds();
        drawSoftShadow (g, devicesArea.toFloat(), 10.0f);
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (devicesArea.toFloat(), 10.0f);
        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("MIDI devices", devicesArea.getX() + 12.0f, devicesArea.getY() + 7.0f,
                    devicesArea.getWidth() - 24.0f, 20.0f, juce::Justification::centredLeft);

        const auto count = juce::String (midiDevices.size());
        g.setColour (SCol::muted);
        g.setFont (uiFont (10.0f));
        g.drawText (count, devicesArea.getRight() - 34.0f, devicesArea.getY() + 7.0f,
                    22.0f, 20.0f, juce::Justification::centredRight);

        const auto rows = devicesArea.withTrimmedTop (34).withTrimmedBottom (8);
        g.saveState();
        g.reduceClipRegion (rows);
        if (midiDevices.isEmpty())
        {
            g.setColour (SCol::muted);
            g.setFont (uiFont (11.0f));
            g.drawText ("No devices connected", rows.reduced (12, 0),
                        juce::Justification::centredLeft, true);
        }
        else
        {
            constexpr int rowHeight = 26;
            for (int i = midiDeviceScrollOffset; i < midiDevices.size(); ++i)
            {
                const int y = rows.getY() + (i - midiDeviceScrollOffset) * rowHeight;
                if (y >= rows.getBottom())
                    break;

                if (i == hoveredMidiDevice)
                {
                    g.setColour (SCol::primary.withAlpha (0.10f));
                    g.fillRoundedRectangle (juce::Rectangle<float> ((float) rows.getX() + 4.0f,
                                                                    (float) y + 1.0f,
                                                                    (float) rows.getWidth() - 8.0f,
                                                                    (float) rowHeight - 2.0f),
                                            6.0f);
                }

                g.setColour (midiDeviceActive[i] ? SCol::success : SCol::muted);
                g.fillEllipse ((float) rows.getX() + 10.0f, (float) y + 9.0f, 7.0f, 7.0f);
                g.setColour (midiDeviceActive[i] ? SCol::text : SCol::muted);
                g.setFont (uiFont (10.5f));
                g.drawText (midiDevices[i], rows.getX() + 24, y, rows.getWidth() - 36,
                            rowHeight, juce::Justification::centredLeft, true);
            }
        }
        g.restoreState();
    }

    const auto tb = toggleBounds();
    g.setColour (SCol::muted);
    const float cx = collapsed ? (float) tb.getCentreX() : (float) tb.getX() + 20.0f;
    const float cy = (float) tb.getCentreY();
    juce::Path panelIcon;
    panelIcon.addRoundedRectangle (cx - 9.0f, cy - 7.0f, 18.0f, 14.0f, 3.0f);
    g.strokePath (panelIcon, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
    g.drawLine (cx + (collapsed ? 3.0f : -3.0f), cy - 5.0f,
                cx + (collapsed ? 3.0f : -3.0f), cy + 5.0f, 1.6f);

}

void NavSidebar::mouseMove (const juce::MouseEvent& e)
{
    int found = -1;

    for (int i = 0; i < 5; ++i)
        if (itemBounds (i).contains (e.getPosition()))
            found = i;

    if (found != hover)
    {
        hover = found;
        repaint();
    }

    const auto deviceRows = midiDevicesBounds().withTrimmedTop (34).withTrimmedBottom (8);
    int midiDevice = -1;
    if (! collapsed && deviceRows.contains (e.getPosition()))
    {
        const int row = midiDeviceScrollOffset + (e.y - deviceRows.getY()) / 26;
        if (juce::isPositiveAndBelow (row, midiDevices.size()))
            midiDevice = row;
    }

    if (midiDevice != hoveredMidiDevice)
    {
        hoveredMidiDevice = midiDevice;
        repaint (midiDevicesBounds());
    }

    setMouseCursor (midiDevice >= 0 ? juce::MouseCursor::PointingHandCursor
                                    : juce::MouseCursor::NormalCursor);

    static const char* hints[] { "Connect devices and route audio or MIDI.",
                                 "Build and arrange your controller widgets.",
                                 "Mix and adjust your audio channels.",
                                 "Play drum beats and rhythm accompaniment.",
                                 "Configure devices, plugins, and appearance." };
    if (juce::isPositiveAndBelow (found, 5))
        setTooltip (hints[found]);
    else if (! collapsed && midiDevicesBounds().contains (e.getPosition()))
        setTooltip ("Click an input or output to turn it on or off; double-click for its settings. You can enable more than one output. Scroll to see all devices.");
    else if (! collapsed && phoneBounds().contains (e.getPosition()))
        setTooltip ("Double-click Phone controller to show the Connect phone pairing panel.");
    else if (toggleBounds().contains (e.getPosition()))
        setTooltip ("Collapse or expand navigation");
    else
        setTooltip ({});
}

void NavSidebar::mouseExit (const juce::MouseEvent&)
{
    if (hover != -1 || hoveredMidiDevice != -1)
    {
        hover = -1;
        hoveredMidiDevice = -1;
        repaint();
    }
    setTooltip ({});
}

void NavSidebar::mouseDown (const juce::MouseEvent& e)
{
    if (toggleBounds().contains (e.getPosition()))
    {
        if (onToggleCollapse)
            onToggleCollapse();

        return;
    }

    if (! collapsed && phoneBounds().contains (e.getPosition()))
    {
        const auto now = juce::Time::getMillisecondCounter();

        if (lastPhoneClickMs != 0 && now - lastPhoneClickMs <= 500)
        {
            lastPhoneClickMs = 0;

            if (onPhoneDoubleClick)
                onPhoneDoubleClick();
        }
        else
        {
            lastPhoneClickMs = now;
        }
        return;
    }

    const auto deviceRows = midiDevicesBounds().withTrimmedTop (34).withTrimmedBottom (8);
    if (! collapsed && deviceRows.contains (e.getPosition()))
    {
        const int row = midiDeviceScrollOffset + (e.y - deviceRows.getY()) / 26;
        if (juce::isPositiveAndBelow (row, midiDevices.size()))
        {
            const auto now = juce::Time::getMillisecondCounter();
            const bool doubleClick = row == lastMidiClickRow
                                     && lastMidiClickMs != 0
                                     && now - lastMidiClickMs <= 500;

            if (doubleClick)
            {
                lastMidiClickRow = -1;
                lastMidiClickMs = 0;

                // undo the first click's on/off toggle, then open the device's settings
                if (onMidiDeviceClick)
                    onMidiDeviceClick (row);

                if (onMidiDeviceDoubleClick)
                    onMidiDeviceDoubleClick (row);
            }
            else
            {
                lastMidiClickRow = row;
                lastMidiClickMs = now;

                if (onMidiDeviceClick)
                    onMidiDeviceClick (row);
            }
        }
        return;
    }

    for (int i = 0; i < 5; ++i)
    {
        if (itemBounds (i).contains (e.getPosition()))
        {
            if (onSelect)
                onSelect (i);

            return;
        }
    }
}

void NavSidebar::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (collapsed || ! midiDevicesBounds().contains (e.getPosition()))
        return;

    const int visibleRows = juce::jmax (1, (midiDevicesBounds().getHeight() - 42) / 26);
    const int maximumOffset = juce::jmax (0, midiDevices.size() - visibleRows);
    midiDeviceScrollOffset = juce::jlimit (0, maximumOffset,
                                           midiDeviceScrollOffset - juce::roundToInt (wheel.deltaY * 3.0f));
    repaint (midiDevicesBounds());
}

juce::Rectangle<int> NavSidebar::midiDevicesBounds() const
{
    const int phoneTop = toggleBounds().getY() - 68;
    const int top = itemBounds (4).getBottom() + 14;
    return { 8, top, getWidth() - 16, juce::jmax (0, phoneTop - top - 12) };
}

juce::Rectangle<int> NavSidebar::phoneBounds() const
{
    return { 8, toggleBounds().getY() - 68, getWidth() - 16, 58 };
}

void NavSidebar::setMidiDevices (const juce::StringArray& devices,
                                 const juce::StringArray& identifiers,
                                 const juce::Array<bool>& inputs,
                                 const juce::Array<bool>& active)
{
    bool unchanged = midiDevices.joinIntoString ("\n") == devices.joinIntoString ("\n")
                  && midiDevices.size() == identifiers.size()
                  && midiDeviceIdentifiers.size() == identifiers.size()
                  && midiDeviceInputs.size() == inputs.size()
                  && midiDeviceActive.size() == active.size();

    for (int i = 0; unchanged && i < identifiers.size(); ++i)
        unchanged = midiDeviceIdentifiers[i] == identifiers[i]
                 && midiDeviceInputs[i] == inputs[i]
                 && midiDeviceActive[i] == active[i];

    if (unchanged)
        return;

    midiDevices = devices;
    midiDeviceIdentifiers = identifiers;
    midiDeviceInputs = inputs;
    midiDeviceActive = active;
    const int visibleRows = juce::jmax (0, (midiDevicesBounds().getHeight() - 42) / 26);
    midiDeviceScrollOffset = juce::jlimit (0, juce::jmax (0, midiDevices.size() - visibleRows),
                                           midiDeviceScrollOffset);
    repaint (midiDevicesBounds());
}

//==============================================================================
StatusBar::StatusBar()
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
}

void StatusBar::setState (const juce::String& leftText, const juce::String& rightText,
                          bool midiActivity, const juce::String& contextualHint)
{
    if (left == leftText && right == rightText && midi == midiActivity
        && hoverHint == contextualHint)
        return;

    left = leftText;
    right = rightText;
    midi = midiActivity;
    hoverHint = contextualHint;
    repaint();
}

void StatusBar::paint (juce::Graphics& g)
{
    g.fillAll (SCol::panel);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.5f));
    const int leftWidth = juce::jlimit (240, 480, getWidth() - 800);
    g.drawText (left, 14, 0, leftWidth, getHeight(), juce::Justification::centredLeft, true);

    const int hintWidth = juce::jlimit (220, 380, getWidth() / 4);
    const int hintX = getWidth() - hintWidth - 14;
    const int textX = leftWidth + 26;
    const int textWidth = juce::jmax (130, hintX - textX - 22);

    g.setColour (midi ? SCol::primary : SCol::secondary);
    g.fillEllipse ((float) textX - 16.0f, (float) getHeight() * 0.5f - 4.0f, 8.0f, 8.0f);

    g.setColour (SCol::muted);
    g.drawText (right, textX, 0, textWidth, getHeight(), juce::Justification::centredLeft, true);

    if (hoverHint.isNotEmpty())
    {
        g.setColour (SCol::text);
        g.drawText (hoverHint, hintX, 0, hintWidth, getHeight(),
                    juce::Justification::centredRight, true);
    }
}

//==============================================================================
ColourOverrideDialog::ColourOverrideDialog (juce::Colour current, bool,
                                            std::function<void (juce::Colour, bool)> onDone)
    : callback (std::move (onDone))
{
    selector.setCurrentColour (current, juce::dontSendNotification);
    selector.setColour (juce::ColourSelector::backgroundColourId, SCol::panel);
    selector.addChangeListener (this);
    addAndMakeVisible (selector);

    hex.setFont (uiFont (13.0f));
    hex.setText (Theme::toHex (current), false);
    hex.setInputRestrictions (7, "#0123456789abcdefABCDEF");
    hex.onTextChange = [this]
    {
        juce::Colour c;

        if (Theme::parseHex (hex.getText(), c))
            selector.setCurrentColour (c, juce::dontSendNotification);
    };
    addAndMakeVisible (hex);

    okButton.setColour (juce::TextButton::buttonOnColourId, SCol::primary);
    okButton.onClick = [this] { finish (selector.getCurrentColour(), false); };
    addAndMakeVisible (okButton);

    themeButton.onClick = [this] { finish (selector.getCurrentColour(), true); };
    addAndMakeVisible (themeButton);

    setSize (340, 360);
}

void ColourOverrideDialog::changeListenerCallback (juce::ChangeBroadcaster*)
{
    hex.setText (Theme::toHex (selector.getCurrentColour()), false);
}

void ColourOverrideDialog::finish (juce::Colour colour, bool useTheme)
{
    if (callback)
    {
        auto cb = callback;
        callback = nullptr;
        cb (colour, useTheme);
    }

    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();
}

void ColourOverrideDialog::paint (juce::Graphics& g)
{
    g.fillAll (SCol::panel);
}

void ColourOverrideDialog::resized()
{
    auto area = getLocalBounds().reduced (12);
    selector.setBounds (area.removeFromTop (256));
    area.removeFromTop (8);
    hex.setBounds (area.removeFromTop (28));
    area.removeFromTop (8);

    auto row = area.removeFromTop (30);
    themeButton.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (8);
    okButton.setBounds (row);
}

void showColourOverrideDialog (juce::Component* parent, juce::Colour current, bool hasOverride,
                               std::function<void (juce::Colour, bool useTheme)> onDone)
{
    auto content = std::make_unique<ColourOverrideDialog> (current, hasOverride, std::move (onDone));

    if (parent != nullptr)
        juce::CallOutBox::launchAsynchronously (std::move (content), parent->getScreenBounds(), nullptr);
}

//==============================================================================
WelcomeDialog::WelcomeDialog()
{
    continueButton.onClick = [this]
    {
        if (onContinue)
            onContinue (light, starterLayout);

        setVisible (false);
    };
    addAndMakeVisible (continueButton);
    setSize (1280, 800);
}

void WelcomeDialog::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.55f));

    const juce::Rectangle<int> card (380, 190, 520, 420);
    drawSoftShadow (g, card.toFloat(), 12.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (card.toFloat(), 12.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (20.0f, true));
    g.drawText ("Welcome to Surface", card.getX() + 28, card.getY() + 22, 400, 30,
                juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText ("Choose your look", card.getX() + 28, card.getY() + 66, 300, 18,
                juce::Justification::centredLeft);

    for (int i = 0; i < 2; ++i)
    {
        const bool on = (i == 0) == light;
        const auto r = (i == 0) ? lightRect : darkRect;
        drawSoftShadow (g, r.toFloat(), 10.0f);
        g.setColour (on ? SCol::primary : SCol::surface);
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (on ? juce::Colours::white : SCol::text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (i == 0 ? "Light" : "Dark", r, juce::Justification::centred);
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText ("Where do you want to start?", card.getX() + 28, card.getY() + 196, 300, 18,
                juce::Justification::centredLeft);

    for (int i = 0; i < 2; ++i)
    {
        const bool on = (i == 0) ? ! starterLayout : starterLayout;
        const auto r = (i == 0) ? emptyRect : starterRect;
        drawSoftShadow (g, r.toFloat(), 8.0f);
        g.setColour (on ? SCol::primary.withAlpha (0.18f) : SCol::surface);
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (on ? SCol::primary : SCol::text);
        g.setFont (uiFont (12.5f, true));
        g.drawText (i == 0 ? "Start with an empty rig" : "Load a starter layout", r,
                    juce::Justification::centred);
    }
}

void WelcomeDialog::resized()
{
    lightRect = { 408, 296, 222, 86 };
    darkRect = { 650, 296, 222, 86 };
    emptyRect = { 408, 420, 222, 40 };
    starterRect = { 650, 420, 222, 40 };
    continueRect = { 772, 548, 100, 32 };
    continueButton.setBounds (continueRect);
}

void WelcomeDialog::mouseDown (const juce::MouseEvent& e)
{
    if (lightRect.contains (e.getPosition())) { light = true; repaint(); }
    else if (darkRect.contains (e.getPosition())) { light = false; repaint(); }
    else if (emptyRect.contains (e.getPosition())) { starterLayout = false; repaint(); }
    else if (starterRect.contains (e.getPosition())) { starterLayout = true; repaint(); }
}

bool WelcomeDialog::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress (juce::KeyPress::returnKey))
    {
        continueButton.triggerClick();
        return true;
    }

    return false;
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

static juce::Rectangle<float> midiGearBounds (juce::Rectangle<int> bounds);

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
        const auto bounds = nodeBounds (nodes[(size_t) i]->getId());

        if (nodes[(size_t) i]->isMidiInput() && midiGearBounds (bounds).contains (position.toFloat()))
            return { nodes[(size_t) i]->getId(), 3 };

        if (bounds.contains (position))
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

static juce::Rectangle<float> midiGearBounds (juce::Rectangle<int> bounds)
{
    return juce::Rectangle<float> ((float) bounds.getRight() - 24.0f, (float) bounds.getY() + 4.0f, 17.0f, 17.0f);
}

void GraphView::paintNode (juce::Graphics& g, Node& node, bool selected)
{
    const auto bounds = nodeBounds (node.getId());
    const auto area = bounds.toFloat();
    const bool bypassed = node.bypassed.load();

    if (selected)
    {
        g.setColour (SCol::primary.withAlpha (0.12f));
        g.fillRoundedRectangle (area.expanded (3.0f), 9.0f);
    }

    drawSoftShadow (g, area, 7.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area, 7.0f);

    // accent lives inside the head, never on the border
    g.setColour (bypassed ? SCol::accent.withAlpha (0.05f)
                          : SCol::accent.withAlpha (selected ? 0.32f : 0.16f));
    g.fillRoundedRectangle (area.withHeight (24.0f), 7.0f);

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
        subtitle = "bypassed  " + kDot + "  " + subtitle;

    g.setColour (SCol::dim);
    g.setFont (uiFont (11.0f));
    g.drawText (subtitle, bounds.withTrimmedLeft (12).withTrimmedRight (40)
                              .withTrimmedTop (26).withHeight (18),
                juce::Justification::centredLeft, true);

    if (node.isMidiInput())
    {
        const auto gear = midiGearBounds (bounds);
        g.setColour (SCol::text.withAlpha (selected ? 0.92f : 0.55f));
        drawBundledIcon (g, "nav-settings", gear);
    }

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

    if (hit.port == 3 && hit.node >= 2)
    {
        if (onOpenMidiInputSettings)
            onOpenMidiInputSettings (hit.node);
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

void GraphView::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());

    if (hit.node >= 0 && dynamic_cast<MidiInputNode*> (engine.findNode (hit.node)) != nullptr)
        setTooltip ("Drag to move this MIDI input. Double-click (or click the gear) for transpose, live notes and blocking.");
    else if (hit.node >= 0)
        setTooltip ("Drag to move this device. Double-click to open its editor. Right-click for options.");
    else
        setTooltip ("Right-click the canvas to add a device.");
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
    setTooltip ({});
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

    if (hit.node >= 2 && dynamic_cast<MidiInputNode*> (engine.findNode (hit.node)) != nullptr)
    {
        if (onOpenMidiInputSettings)
            onOpenMidiInputSettings (hit.node);
    }
    else if (hit.node >= 2 && onOpenEditor)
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
        accent = SCol::primary;
    }
    else if (auto* node = engine.findNode (id))
    {
        name = node->getName();
        accent = node->isMixColourOverridden() ? node->getMixColour() : SCol::primary;
    }

    fader.setSliderStyle (juce::Slider::LinearVertical);
    fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    fader.setRange (0.0, 1.5, 0.001);
    fader.getProperties().set ("keepColour", true);
    fader.setColour (juce::Slider::trackColourId, accent);
    fader.setColour (juce::Slider::backgroundColourId, SCol::secondary);

    currentGain = targetGain = isMaster() ? engine.getMasterGain() : engine.getNodeGain (id);
    fader.setValue ((double) currentGain, juce::dontSendNotification);
    // The strip handles the mouse/drag itself so the display can follow the
    // smoothed gain instead of jumping with the pointer.
    fader.setInterceptsMouseClicks (false, false);
    fader.onValueChange = [this]
    {
        if (! draggingFader)
            setGainTarget ((float) fader.getValue());
    };
    addAndMakeVisible (fader);

    muteButton.getProperties().set ("customOn", true);
    muteButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
    muteButton.setColour (juce::TextButton::buttonOnColourId, SCol::danger);
    muteButton.setColour (juce::TextButton::textColourOffId, SCol::text);
    muteButton.setClickingTogglesState (true);
    muteButton.setTooltip ("Mute this device");
    muteButton.onClick = [this]
    {
        engine.setNodeMuted (nodeId, muteButton.getToggleState());
        repaint();
    };
    addChildComponent (muteButton);

    soloButton.getProperties().set ("customOn", true);
    soloButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
    soloButton.setColour (juce::TextButton::buttonOnColourId, SCol::tertiary);
    soloButton.setColour (juce::TextButton::textColourOffId, SCol::text);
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
    const int faderY = 82;
    const int faderHeight = juce::jmax (40, getHeight() - 124);

    if (isMaster())
    {
        const int faderWidth = juce::jlimit (36, 50, stripWidth - 42);
        fader.setBounds (4, faderY, faderWidth, faderHeight);
        return;
    }

    const int buttonWidth = 30;
    const int buttonsX = (stripWidth - (buttonWidth * 2 + 6)) / 2;
    muteButton.setBounds (buttonsX, 46, buttonWidth, 22);
    soloButton.setBounds (buttonsX + buttonWidth + 6, 46, buttonWidth, 22);

    // fader on the left of the strip, meters on the right
    fader.setBounds (4, faderY, juce::jmax (24, getWidth() - 42), faderHeight);
}

void ChannelStrip::applyCurrentGain()
{
    if (isMaster())
        engine.setMasterGain (currentGain);
    else
        engine.setNodeGain (nodeId, currentGain);
}

void ChannelStrip::setGainTarget (float gain)
{
    targetGain = juce::jlimit (0.0f, 1.5f, gain);

    if (AppConfig::get().fineFaders == 0)
    {
        currentGain = targetGain;
        lastSmoothMs = 0.0;
        applyCurrentGain();
        fader.setValue ((double) currentGain, juce::dontSendNotification);
        repaint();
    }
    else
    {
        lastSmoothMs = 0.0;
    }
}

void ChannelStrip::setGainFromMouse (const juce::MouseEvent& e)
{
    const auto b = fader.getBounds();
    const float top = (float) b.getY() + 2.0f;
    const float height = (float) juce::jmax (1, b.getHeight() - 4);
    const float t = juce::jlimit (0.0f, 1.0f, 1.0f - ((float) e.getPosition().getY() - top) / height);
    setGainTarget (t * 1.5f);

    if (AppConfig::get().fineFaders >= 3)
    {
        fader.getProperties().set ("fineTouchX", (double) (e.getPosition().getX() - b.getX()));
        fader.getProperties().set ("fineTouchY", (double) (e.getPosition().getY() - b.getY()));
        fader.getProperties().set ("fineTouchMs", juce::Time::getMillisecondCounterHiRes());
        fader.repaint();
    }
}

void ChannelStrip::refresh()
{
    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const bool gainSlewing = std::abs (targetGain - currentGain) > 0.0004f;
    const int glowMode = (gainSlewing && fineMode >= 3) ? fineMode : 0;
    const int previousGlow = (int) fader.getProperties().getWithDefault ("fineGlow", 0);
    fader.getProperties().set ("fineMode", fineMode);
    const double touchMs = (double) fader.getProperties().getWithDefault ("fineTouchMs", -100000.0);
    const double touchAge = touchMs > 0.0 ? nowMs - touchMs : -1.0;
    const bool touchRecent = fineMode >= 3 && touchAge >= 0.0 && touchAge < 520.0;

    if (previousGlow != glowMode)
    {
        fader.getProperties().set ("fineGlow", glowMode);
        fader.repaint();
    }
    else if (glowMode != 0 || touchRecent)
    {
        fader.repaint();
    }

    if (gainSlewing)
    {
        if (fineMode == 0)
        {
            currentGain = targetGain;
        }
        else
        {
            const double dt = lastSmoothMs > 0.0 ? juce::jlimit (5.0, 100.0, nowMs - lastSmoothMs) : 33.0;
            lastSmoothMs = nowMs;
            currentGain += (targetGain - currentGain) * (float) fineFaderAlpha (fineMode, dt);

            if (std::abs (targetGain - currentGain) < 0.0004f)
                currentGain = targetGain;
        }

        applyCurrentGain();
        fader.setValue ((double) currentGain, juce::dontSendNotification);
        repaint();
    }

    const auto readMeter = [this] (int channel) -> float
    {
        return isMaster() ? engine.getMasterPeak (channel) : engine.getMeter (nodeId, channel);
    };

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

    repaint();
}

void ChannelStrip::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds();

    drawSoftShadow (g, area.toFloat(), 10.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (area.toFloat(), 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (12.5f, true));
    g.drawText (name, area.withHeight (34).reduced (6, 0), juce::Justification::centred, true);

    const float gain = isMaster() ? engine.getMasterGain() : engine.getNodeGain (nodeId);

    if (isMaster())
    {
        const int faderBottom = 82 + juce::jmax (40, getHeight() - 124);
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("Out", area.getX(), faderBottom + 6, area.getWidth(), 18,
                    juce::Justification::centred);
        g.drawText (juce::String (juce::Decibels::gainToDecibels (gain, -60.0f), 1) + " dB",
                    area.getX(), faderBottom + 24, area.getWidth(), 18,
                    juce::Justification::centred);
        return;
    }
    else
    {
        // 12 segment meter per channel, right of the fader
        const juce::Rectangle<int> meterArea (getWidth() - 27, 82, 23,
                                              juce::jmax (40, getHeight() - 124));
        const int segH = 22;
        const int segGap = 4;

        for (int ch = 0; ch < 2; ++ch)
        {
            const float peak = juce::jlimit (0.0f, 1.0f, ch == 0 ? meterL : meterR);
            const float hold = juce::jlimit (0.0f, 1.0f, ch == 0 ? holdL : holdR);
            const int lit = juce::jlimit (0, 12, (int) std::ceil (std::sqrt (peak) * 12.0f - 0.001f));
            const int holdSegment = hold > 0.001f ? juce::jlimit (1, 12, (int) std::ceil (std::sqrt (hold) * 12.0f - 0.001f)) : 0;

            for (int s = 0; s < 12; ++s)
            {
                const bool on = (s < lit) || (s == holdSegment - 1 && s >= lit && holdFrames > 0);
                juce::Colour c = SCol::secondary;

                if (on)
                    c = (s >= 11) ? SCol::danger : (s >= 9 ? SCol::tertiary : SCol::primary);

                const int y = meterArea.getBottom() - (s + 1) * segH - s * segGap;
                g.setColour (c);
                g.fillRoundedRectangle ((float) (meterArea.getX() + ch * 13), (float) y,
                                        10.0f, (float) segH, 2.0f);
            }
        }
    }
}

void ChannelStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showStripMenu();
        return;
    }

    if (e.mods.isLeftButtonDown() && fader.getBounds().contains (e.getPosition()))
    {
        draggingFader = true;
        setGainFromMouse (e);
    }
}

void ChannelStrip::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingFader)
        setGainFromMouse (e);
}

void ChannelStrip::mouseUp (const juce::MouseEvent&)
{
    draggingFader = false;
}

void ChannelStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! isMaster() && fader.getBounds().contains (e.getPosition()))
        setGainTarget (1.0f);
}

void ChannelStrip::showStripMenu()
{
    if (isMaster())
        return;

    juce::PopupMenu menu;
    menu.addSectionHeader (name);
    menu.addItem (1, "Rename...");
    menu.addItem (2, "Reset fader to 0 dB");
    menu.addSeparator();
    menu.addItem (3, "Colour...");
    menu.addItem (4, "Use theme colour");

    juce::Component::SafePointer<ChannelStrip> safe (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                        [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 2)
        {
            safe->setGainTarget (1.0f);
            return;
        }

        if (result == 3)
        {
            auto* node = safe->engine.findNode (safe->nodeId);
            juce::Component::SafePointer<ChannelStrip> inner (safe);
            const int nodeId = safe->nodeId;
            const bool has = node != nullptr && node->isMixColourOverridden();
            const auto current = has ? node->getMixColour() : SCol::primary;

            showColourOverrideDialog (safe.getComponent(), current, has,
                                      [inner, nodeId] (juce::Colour c, bool useTheme)
            {
                if (inner == nullptr)
                    return;

                inner->engine.setNodeMixColourOverride (nodeId, c, ! useTheme);
            });
            return;
        }

        if (result == 4)
        {
            auto* node = safe->engine.findNode (safe->nodeId);
            safe->engine.setNodeMixColourOverride (safe->nodeId,
                                                    node != nullptr ? node->getMixColour() : SCol::primary,
                                                    false);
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

void MixView::refresh()
{
    repaint();
}

void MixView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (juce::String (juce::jmax (1, strips.size())) + " channels  " + kDot + "  2 buses",
                32, 48, 300, 18, juce::Justification::centredLeft);

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Mixer", 32, 26, 200, 20, juce::Justification::centredLeft);
}

void MixView::resized()
{
    const int total = strips.size();

    if (total == 0)
        return;

    const int channels = total - 1;
    const int masterW = 128;
    const int gap = 8;
    const int top = 74;
    const int mixerRight = getWidth() - 22;
    const int stripHeight = juce::jmax (140, getHeight() - top - 24);
    const int masterX = mixerRight - masterW;

    int stripW = 92;

    if (channels > 0)
    {
        const int available = masterX - 32 - gap;
        stripW = juce::jlimit (48, 132, (available - gap * (channels - 1)) / channels);
    }

    int x = 32;

    for (int i = 0; i < total; ++i)
    {
        if (i == total - 1)
        {
            strips[i]->setBounds (masterX, top, masterW, stripHeight);
            continue;
        }

        strips[i]->setBounds (x, top, stripW, stripHeight);
        x += stripW + gap;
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

    hint.setVisible (false);
    addChildComponent (hint);

    editButton.onClick = [this] { setEditMode (! editMode); };
    editButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
    editButton.setColour (juce::TextButton::buttonOnColourId, SCol::primary.withAlpha (0.14f));
    editButton.setColour (juce::TextButton::textColourOnId, SCol::primary);
    editButton.getProperties().set ("softOn", true);
    addAndMakeVisible (editButton);

    panicButton.setColour (juce::TextButton::buttonColourId, SCol::danger);
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.getProperties().set ("keepColour", true);
    panicButton.getProperties().set ("noOn", true);
    panicButton.onClick = [this] { engine.panic(); };
    addAndMakeVisible (panicButton);

    fineButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
    fineButton.setColour (juce::TextButton::textColourOffId, SCol::text);
    fineButton.setTooltip ("Fine faders: smooth fader and knob movement");
    fineButton.onClick = [this] { showFineFadersMenu(); };
    addAndMakeVisible (fineButton);
    updateFineButton();

    inspectorButton.setClickingTogglesState (true);
    inspectorButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
    inspectorButton.setColour (juce::TextButton::buttonOnColourId, SCol::primary.withAlpha (0.14f));
    inspectorButton.setColour (juce::TextButton::textColourOnId, SCol::primary);
    inspectorButton.getProperties().set ("softOn", true);
    inspectorButton.onClick = [this]
    {
        inspectorOpen = inspectorButton.getToggleState();
        updateInspector();
        resized();
        repaint();
    };
    addAndMakeVisible (inspectorButton);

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
            copy.bounds.translate (18, 18);

            const int logicalCanvasWidth = juce::roundToInt ((float) canvasArea.getWidth() / widgetScaleX());
            const int maxX = juce::jmax (0, logicalCanvasWidth - copy.bounds.getWidth());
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
    colourPickerButton.onClick = [this] { chooseWidgetColour(); };

    for (auto* button : { &addFaderButton, &addKnobButton, &addButtonButton, &addLabelButton, &deleteWidget, &duplicateWidget,
                          &colourPickerButton })
        addChildComponent (*button);

    // item id = node id; 1 means "No device". Node ids start at 2, so they never clash.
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
            updateInspector();
            repaint();
        }
    };
    addChildComponent (parameterBox);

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

    midiLearn.onClick = [this]
    {
        auto* widget = findWidget (selectedWidget);

        if (widget == nullptr || widget->nodeId < 0 || widget->paramIndex < 0)
        {
            inspectorStatus.setText ("Pick a device and parameter first", juce::dontSendNotification);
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

    quickLearn.onClick = [this]
    {
        auto* widget = findWidget (selectedWidget);

        if (widget == nullptr)
            return;

        // step 1: the plugin parameter. Step 2 (the CC) is armed by the timer once step 1 is known.
        if (startParameterLearn (widget->id, widget->nodeId))
        {
            quickLearning = true;
            inspectorStatus.setText ("Quick learn: move a plugin control in its window",
                                     juce::dontSendNotification);
        }
    };
    addChildComponent (quickLearn);

    showOnPhone.setVisible (false);
    addChildComponent (showOnPhone);

    labelEditor.setFont (uiFont (13.0f));
    labelEditor.setColour (juce::TextEditor::backgroundColourId, SCol::surface);
    labelEditor.setColour (juce::TextEditor::outlineColourId, SCol::border);
    labelEditor.setColour (juce::TextEditor::focusedOutlineColourId, SCol::border);
    labelEditor.setColour (juce::TextEditor::textColourId, SCol::text);
    labelEditor.onTextChange = [this]
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            if (widget->label != labelEditor.getText())
            {
                widget->label = labelEditor.getText();
                saveLayout();
                repaint();
            }
        }
    };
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
    addChildComponent (labelEditor);

    applyLabel.setVisible (false);
    addChildComponent (applyLabel);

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
    inspectorStatus.setColour (juce::Label::textColourId, SCol::muted);
    inspectorStatus.setVisible (false);
    addChildComponent (inspectorStatus);

    pitchLabel.setFont (uiFont (10.0f, true));
    pitchLabel.setColour (juce::Label::textColourId, SCol::muted);
    pitchLabel.setText ("PITCH", juce::dontSendNotification);
    addChildComponent (pitchLabel);

    modLabel.setFont (uiFont (10.0f, true));
    modLabel.setColour (juce::Label::textColourId, SCol::muted);
    modLabel.setText ("MOD", juce::dontSendNotification);
    addChildComponent (modLabel);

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
        pitch.setValue (8192.0, juce::sendNotificationSync);
    };
    addChildComponent (pitch);

    mod.setSliderStyle (juce::Slider::LinearVertical);
    mod.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    mod.setRange (0.0, 127.0, 1.0);
    mod.setValue (0.0, juce::dontSendNotification);
    mod.onValueChange = [this]
    {
        engine.sendMidiMessage (juce::MidiMessage::controllerEvent (1, 1, (int) mod.getValue()));
    };
    addChildComponent (mod);

    keyboard = std::make_unique<juce::MidiKeyboardComponent> (engine.keyboardState(),
                                                              juce::MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setKeyWidth (16.0f);
    keyboard->setAvailableRange (0, 127);
    keyboard->setLowestVisibleKey (12);
    keyboard->setColour (juce::MidiKeyboardComponent::whiteNoteColourId, SCol::surface);
    keyboard->setColour (juce::MidiKeyboardComponent::blackNoteColourId, Theme::isLight() ? juce::Colour (0xff18222d) : juce::Colour (0xff050709));
    keyboard->setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, SCol::border);
    keyboard->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, SCol::primary);
    keyboard->setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId,
                         SCol::primary.withAlpha (0.25f));
    keyboard->setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colours::transparentBlack);
    keyboard->setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    addChildComponent (*keyboard);

    auto shiftOctave = [this] (int delta)
    {
        octaveShift = juce::jlimit (-1, 1, octaveShift + delta);
        keyboard->setLowestVisibleKey (12 + octaveShift * 12);
        repaint();
    };

    for (auto* button : { &octaveDown, &octaveUp })
    {
        button->setColour (juce::TextButton::buttonColourId, SCol::surface);
        addChildComponent (*button);
    }

    octaveDown.onClick = [shiftOctave] { shiftOctave (-1); };
    octaveUp.onClick = [shiftOctave] { shiftOctave (1); };

    setKeyboardVisible (AppConfig::get().keyboardVisible);

    layoutLoaded = loadLayout();
    if (layoutLoaded)
        repairPairings();

    updateInspector();
    startTimerHz (30);   // CC feedback and parameter sync
}

void VisualView::setKeyboardVisible (bool shouldShow)
{
    AppConfig::get().keyboardVisible = shouldShow;
    AppConfig::get().save();

    juce::Component* keys[] { &pitchLabel, &modLabel, &pitch, &mod, &octaveDown, &octaveUp };

    for (auto* c : keys)
        c->setVisible (shouldShow);

    if (keyboard != nullptr)
        keyboard->setVisible (shouldShow);

    resized();
    repaint();
}
VisualView::~VisualView()
{
    saveLayout();
}

bool VisualView::loadLayout()
{
    const auto file = engine.getAppDir().getChildFile ("layout-v4.xml");

    if (! file.existsAsFile())
        return false;

    auto xml = juce::XmlDocument::parse (file);

    if (xml == nullptr || xml->getIntAttribute ("version", 1) < 5)
        return false;

    widgets.clear();
    nextWidgetId = 1;

    for (auto* element : xml->getChildWithTagNameIterator ("Widget"))
    {
        Widget widget;
        widget.id = element->getIntAttribute ("id", nextWidgetId);
        const int savedNode = element->getIntAttribute ("node", -1);
        widget.nodeId = savedNode >= 2 ? savedNode : -1;
        widget.paramIndex = element->getIntAttribute ("param", -1);
        widget.cc = element->getIntAttribute ("cc", -1);
        widget.channel = element->getIntAttribute ("channel", 1);
        widget.showOnPhone = element->getBoolAttribute ("phone", true);
        widget.pairId = element->getIntAttribute ("pair", -1);
        widget.storedValue = (float) element->getDoubleAttribute ("stored", -1.0);
        widget.label = element->getStringAttribute ("label");
        widget.value = (float) element->getDoubleAttribute ("value", 0.0);
        widget.bounds = { element->getIntAttribute ("x"), element->getIntAttribute ("y"),
                          element->getIntAttribute ("w", 84), element->getIntAttribute ("h", 262) };

        juce::Colour c;

        if (Theme::parseHex (element->getStringAttribute ("colour"), c))
            widget.overrideColour = c.getARGB();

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

    targetValues.clear();
    displayValues.clear();
    return ! widgets.empty();
}

bool VisualView::repairPairings()
{
    bool changed = false;

    for (auto& button : widgets)
    {
        if (button.type != Widget::Type::button || button.pairId < 0)
            continue;

        const int centreX = button.bounds.getCentreX();
        const Widget* best = nullptr;
        int bestDistance = 100000;

        for (const auto& fader : widgets)
        {
            if (fader.type != Widget::Type::fader)
                continue;

            // the mute belongs to the fader above it in the same column
            if (fader.bounds.getBottom() > button.bounds.getBottom() + 6)
                continue;

            const int distance = std::abs (fader.bounds.getCentreX() - centreX);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = &fader;
            }
        }

        if (best != nullptr && best->id != button.pairId
            && bestDistance <= juce::jmax (80, best->bounds.getWidth()))
        {
            juce::Logger::writeToLog ("[surface] repaired mute pairing: widget " + juce::String (button.id)
                                      + " (" + button.label + ") -> fader " + juce::String (best->id)
                                      + " (" + best->label + ")");
            button.pairId = best->id;
            changed = true;
        }
    }

    if (changed && layoutLoaded)
        saveLayout();

    return changed;
}

void VisualView::saveLayout()
{
    if (! layoutLoaded)
        return;

    if (onLayoutChanged)
        onLayoutChanged();

    juce::XmlElement root ("VisualLayout");
    root.setAttribute ("version", 5);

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
        element->setAttribute ("colour", widget.overrideColour != 0
                                             ? Theme::toHex (juce::Colour (widget.overrideColour))
                                             : juce::String());
        element->setAttribute ("pair", widget.pairId);
        element->setAttribute ("stored", (double) widget.storedValue);
        element->setAttribute ("value", (double) widget.value);
        element->setAttribute ("label", widget.label);
        element->setAttribute ("x", widget.bounds.getX());
        element->setAttribute ("y", widget.bounds.getY());
        element->setAttribute ("w", widget.bounds.getWidth());
        element->setAttribute ("h", widget.bounds.getHeight());
    }


    root.writeTo (engine.getAppDir().getChildFile ("layout-v4.xml"));
}

void VisualView::makeDefaultWidgets()
{
    widgets.clear();
    nextWidgetId = 1;
    selectedWidget = -1;

    static const char* faderNames[9] { "Bass", "Keys", "Pad", "Lead", "Drums", "FX", "Vox", "Perc", "Aux" };
    static const float faderValues[9] { 0.45f, 0.66f, 0.52f, 0.73f, 0.59f, 0.45f, 0.66f, 0.38f, 0.54f };
    static const char* knobNames[9] { "Reverb", "Delay", "Chorus", "Drive", "Filter", "Width", "Tone", "Pan", "Level" };
    static const float knobValues[9] { 0.26f, 0.32f, 0.36f, 0.42f, 0.48f, 0.52f, 0.44f, 0.50f, 0.58f };
    static const juce::uint32 faderColours[9] {
        0xff38bdf8, 0xffa78bfa, 0xfffb7185, 0xfffbbf24,
        0xff34d399, 0xff60a5fa, 0xffc084fc, 0xfffb923c, 0xff22d3ee
    };

    for (int i = 0; i < 9; ++i)
    {
        Widget fader;
        fader.id = nextWidgetId++;
        fader.type = Widget::Type::fader;
        fader.cc = 20 + i;
        fader.channel = 1;
        fader.value = faderValues[i];
        fader.label = faderNames[i];
        fader.overrideColour = faderColours[i];
        fader.bounds = { 8 + i * 98, 4, 84, 236 };
        widgets.push_back (fader);

        Widget mute;
        mute.id = nextWidgetId++;
        mute.type = Widget::Type::button;
        mute.label = "Mute";
        mute.value = 0.0f;
        mute.pairId = fader.id;
        mute.overrideColour = faderColours[i];
        mute.bounds = { 8 + i * 98, 244, 84, 20 };
        widgets.push_back (mute);

        Widget action;
        action.id = nextWidgetId++;
        action.type = Widget::Type::button;
        action.label = "On";
        action.value = 1.0f;
        action.overrideColour = faderColours[i];
        action.bounds = { 8 + i * 98, 268, 84, 20 };
        widgets.push_back (action);
    }

    for (int i = 0; i < 9; ++i)
    {
        Widget knob;
        knob.id = nextWidgetId++;
        knob.type = Widget::Type::knob;
        knob.cc = 60 + i;
        knob.channel = 1;
        knob.value = knobValues[i];
        knob.label = knobNames[i];
        knob.overrideColour = faderColours[i];
        knob.bounds = { 10 + i * 98, 292, 80, 76 };
        widgets.push_back (knob);
    }

    targetValues.clear();
    displayValues.clear();
}
void VisualView::refresh()
{
    hint.setText ({}, juce::dontSendNotification);

    if (widgets.empty())
    {
        if (! loadLayout())
            makeDefaultWidgets();

        layoutLoaded = true;
        repairPairings();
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

    inRow = 0;
    x = 16;
    y += 60;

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

    layoutLoaded = true;
    saveLayout();
    updateInspector();
    refresh();
}

void VisualView::resetWidgets()
{
    engine.getAppDir().getChildFile ("layout-v2.xml").deleteFile();
    engine.getAppDir().getChildFile ("layout-v4.xml").deleteFile();

    widgets.clear();
    nextWidgetId = 1;
    selectedWidget = -1;
    layoutLoaded = true;
    makeDefaultWidgets();
    saveLayout();
    updateInspector();
    repaint();
}

void VisualView::setEditMode (bool shouldEdit)
{
    editMode = shouldEdit;
    animating = AppConfig::get().animationsOn;

    if (animating)
        startTimerHz (60);
    else
    {
        inspectorSlide = editMode ? 1.0f : 0.0f;
        pressGlow = 0.0f;
        startTimerHz (30);
    }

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
    auto* widget = findWidget (selectedWidget);
    const bool has = widget != nullptr;
    const bool insp = inspectorOpen;

    labelEditor.setVisible (insp && has);

    for (auto* b : { &addFaderButton, &addKnobButton, &addButtonButton, &addLabelButton })
        b->setVisible (editMode);

    juce::Component* editOnly[] { &deleteWidget, &duplicateWidget, &colourPickerButton, &paramLearn, &paramClear,
                                   &midiLearn, &midiClear, &quickLearn, &toggleMode, &deviceBox, &parameterBox };

    for (auto* b : editOnly)
        b->setVisible (editMode && has && insp);

    if (has)
    {
        labelEditor.setText (widget->label, false);
        toggleMode.setToggleState (widget->toggle, juce::dontSendNotification);
    }

    rebuildDeviceList();
    rebuildParameterList();

    if (has)
    {
        deviceBox.setSelectedId (widget->nodeId >= 2 ? widget->nodeId : 1, juce::dontSendNotification);
        parameterBox.setSelectedId (widget->paramIndex + 1, juce::dontSendNotification);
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
            info += "  " + kDot + "  CC " + juce::String (widget->cc) + " ch " + juce::String (widget->channel);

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
void VisualView::mouseMove (const juce::MouseEvent& e)
{
    if (inspectorOpen && phoneRow.contains (e.getPosition()))
        setTooltip ("Include this fader, knob, or button in the connected Surface phone-controller layout.");
    else if (editMode && canvasArea.contains (e.getPosition()))
        setTooltip ("Drag to move; drag the lower-right handle to resize. Right-click for widget actions.");
    else
        setTooltip ({});
}

int VisualView::widgetAt (juce::Point<int> position) const
{
    position = toWidgetCoordinates (position);

    for (int i = (int) widgets.size(); --i >= 0;)
        if (widgets[(size_t) i].bounds.contains (position))
            return widgets[(size_t) i].id;

    return -1;
}

float VisualView::widgetScaleX() const
{
    int designWidth = 920;
    for (const auto& widget : widgets)
        designWidth = juce::jmax (designWidth, widget.bounds.getRight() + 8);
    return juce::jlimit (0.45f, 1.0f,
                         (float) juce::jmax (1, canvasArea.getWidth()) / (float) designWidth);
}

juce::Point<int> VisualView::toWidgetCoordinates (juce::Point<int> point) const
{
    point.x = juce::roundToInt ((float) point.x / widgetScaleX());
    return point;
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
    juce::Array<juce::var> items;
    std::vector<const Widget*> visible;
    std::vector<const Widget*> faders;

    for (const auto& widget : widgets)
        if (widget.showOnPhone && widget.type != Widget::Type::label)
            visible.push_back (&widget);

    for (auto* widget : visible)
        if (widget->type == Widget::Type::fader)
            faders.push_back (widget);

    // Phone order follows the Windows visual layout: top rows first, then left to right.
    std::sort (visible.begin(), visible.end(), [] (const Widget* a, const Widget* b)
    {
        const int rowA = a->bounds.getY() / 40;
        const int rowB = b->bounds.getY() / 40;
        if (rowA != rowB) return rowA < rowB;
        if (a->bounds.getX() != b->bounds.getX()) return a->bounds.getX() < b->bounds.getX();
        return a->id < b->id;
    });

    const auto nearestFader = [&faders] (const Widget* w) -> const Widget*
    {
        const Widget* best = nullptr;
        int bestDistance = 1000000;
        for (auto* f : faders)
        {
            const int distance = std::abs (f->bounds.getCentreX() - w->bounds.getCentreX());
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = f;
            }
        }
        return best;
    };

    int order = 0;

    for (auto* widget : visible)
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("id", "w" + juce::String (widget->id));
        entry->setProperty ("kind", widget->type == Widget::Type::knob ? "knob"
                                  : widget->type == Widget::Type::button ? "button" : "fader");
        entry->setProperty ("label", widget->label);
        entry->setProperty ("ch", juce::jlimit (1, 16, widget->channel));

        // no CC means "no CC": omit the field instead of advertising CC 0
        if (widget->cc >= 0)
            entry->setProperty ("cc", juce::jlimit (0, 127, widget->cc));

        entry->setProperty ("v", (double) juce::jlimit (0.0f, 1.0f, widget->value));
        entry->setProperty ("color", Theme::toHex (widgetColour (*widget)));
        entry->setProperty ("order", order++);
        entry->setProperty ("showOnPhone", true);
        entry->setProperty ("x", widget->bounds.getX());
        entry->setProperty ("y", widget->bounds.getY());
        entry->setProperty ("w", widget->bounds.getWidth());
        entry->setProperty ("h", widget->bounds.getHeight());

        const Widget* group = nullptr;
        if (widget->type == Widget::Type::fader)
        {
            group = widget;
        }
        else if (widget->pairId >= 0)
        {
            for (auto* f : faders)
                if (f->id == widget->pairId)
                    group = f;
            if (group == nullptr)
                group = nearestFader (widget);
        }
        else
        {
            group = nearestFader (widget);
        }

        if (group != nullptr)
        {
            entry->setProperty ("group", "w" + juce::String (group->id));
            if (widget->type == Widget::Type::button && widget->pairId >= 0)
                entry->setProperty ("pair", "w" + juce::String (group->id));
        }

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

    if (AppConfig::get().fineFaders >= 3)
    {
        auto& widget = widgets[(size_t) index];

        if (widget.type == Widget::Type::fader || widget.type == Widget::Type::knob)
        {
            const double nowMs = juce::Time::getMillisecondCounterHiRes();

            if (touchFxWidget != widgetId || touchFxFromMouse)
                touchFxStartMs = nowMs;

            touchFxWidget = widgetId;
            touchFxFromMouse = false;
            touchFxDown = true;
            touchFxEndMs = 0.0;

            if (widget.type == Widget::Type::fader)
            {
                const float trackH = juce::jmax (24.0f, (float) widget.bounds.getHeight() - 52.0f);
                touchFxPoint = { widget.bounds.getWidth() * 0.5f,
                                 (float) widget.bounds.getHeight() - 44.0f - widget.value * trackH };
            }
            else
            {
                const float size = juce::jmin (56.0f, (float) widget.bounds.getWidth() - 8.0f,
                                               (float) widget.bounds.getHeight() - 18.0f);
                touchFxPoint = { widget.bounds.getWidth() * 0.5f, 2.0f + size * 0.5f };
            }
        }
    }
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


void VisualView::updateFineButton()
{
    const int mode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    fineButton.setButtonText (juce::String ("Fine: ") + fineFaderNames[mode]);
    fineButton.setColour (juce::TextButton::buttonColourId,
                          mode != 0 ? SCol::primary.withAlpha (0.16f) : SCol::surface);
    fineButton.setColour (juce::TextButton::textColourOffId,
                          mode != 0 ? SCol::primary : SCol::text);
}

void VisualView::showFineFadersMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Fine faders");
    const int current = juce::jlimit (0, 5, AppConfig::get().fineFaders);

    for (int i = 0; i < 6; ++i)
        menu.addItem (i + 1, fineFaderNames[i], true, i == current);

    juce::Component::SafePointer<VisualView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&fineButton)
                            .withMinimumWidth (170),
                        [safe] (int result)
    {
        if (safe != nullptr && result > 0)
            safe->setFineFadersMode (result - 1, true);
    });
}

void VisualView::setFineFadersMode (int mode, bool notify)
{
    mode = juce::jlimit (0, 5, mode);
    const int previous = AppConfig::get().fineFaders;
    AppConfig::get().fineFaders = mode;

    if (mode != previous)
        AppConfig::get().save();

    if (mode < 3)
    {
        touchFxWidget = -1;
        touchFxDown = false;
    }

    if (mode == 0 && ! targetValues.empty())
    {
        for (const auto& entry : targetValues)
        {
            const int index = widgetIndex (entry.first);
            if (index >= 0)
            {
                widgets[(size_t) index].value = entry.second;
                applyWidgetOutput (index);
            }
        }

        targetValues.clear();
        lastFineTickMs = 0.0;
        repaint (canvasArea);
    }

    updateFineButton();

    if (notify && onFineFadersChanged)
        onFineFadersChanged (mode);
}

void VisualView::applyWidgetOutput (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) widgets.size()))
        return;

    auto& widget = widgets[(size_t) index];
    bool droveParameter = false;

    if (widget.nodeId >= 0 && widget.paramIndex >= 0)
    {
        if (auto* node = dynamic_cast<PluginNode*> (engine.findNode (widget.nodeId)))
        {
            node->setParameterValue (widget.paramIndex, widget.value);
            droveParameter = true;
        }
    }

    if (widget.cc >= 0)
    {
        const auto message = juce::MidiMessage::controllerEvent (
            juce::jlimit (1, 16, widget.channel), juce::jlimit (0, 127, widget.cc),
            (int) std::round (widget.value * 127.0f));

        // A widget bound to a plugin parameter already sets it directly. Sending
        // its CC into the plugin graph too makes the plugin's own MIDI CC map
        // respond a second time (MONTAGE maps CC7 to Performance volume, so P1
        // moved C Performance as well). Only CC-only controls need the graph path;
        // hardware feedback still goes out via sendMidiOut.
        if (! droveParameter)
            engine.sendMidiMessage (message);

        engine.sendMidiOut (message);   // lights the knob on the hardware
    }
}

void VisualView::setWidgetValue (int index, float newValue)
{
    if (! juce::isPositiveAndBelow (index, (int) widgets.size()))
        return;

    auto& widget = widgets[(size_t) index];
    const float requested = juce::jlimit (0.0f, 1.0f, newValue);

    // a muted fader keeps the level you set for unmute, but its output stays at
    // zero; without this, moving a muted fader would play, and unmute would
    // restore the position from before the move
    if (widget.type == Widget::Type::fader && requested > 0.0f)
    {
        for (auto& other : widgets)
        {
            if (other.type != Widget::Type::button || other.pairId != widget.id
                || other.value <= 0.5f)
                continue;

            other.storedValue = requested;
            targetValues.erase (widget.id);
            widget.value = 0.0f;
            applyWidgetOutput (index);
            repaint (canvasArea);
            return;
        }
    }

    const bool smoothable = widget.type == Widget::Type::fader || widget.type == Widget::Type::knob;

    if (smoothable && AppConfig::get().fineFaders > 0)
    {
        targetValues[widget.id] = requested;
        return;
    }

    targetValues.erase (widget.id);
    widget.value = requested;
    applyWidgetOutput (index);
    repaint (canvasArea);
}

void VisualView::syncFromPlugin()
{
    bool changed = false;

    for (auto& widget : widgets)
    {
        if (widget.nodeId < 0 || widget.paramIndex < 0 || widget.type == Widget::Type::label)
            continue;

        // our own fine-fader ramp writes the plugin parameter each tick
        if (targetValues.find (widget.id) != targetValues.end())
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

    // Polling a VST3 parameter set is surprisingly costly for some plugins;
    // ~10 Hz is plenty for visual/phone feedback and keeps the audio thread free.
    // Performance Mode halves that (and lowers it further while Visual is hidden).
    const bool perfMode = AppConfig::get().performanceMode;
    const int syncEvery = perfMode ? (isVisible() ? 6 : 9) : 3;

    if (++syncTick >= syncEvery)
    {
        syncTick = 0;
        syncFromPlugin();
    }

    // Fine faders: slew actual values toward their targets, so plugin
    // parameters, MIDI output and the displayed controls all fade together.
    bool fineMoved = false;

    if (! targetValues.empty())
    {
        const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);

        if (fineMode == 0)
        {
            for (const auto& entry : targetValues)
            {
                const int index = widgetIndex (entry.first);
                if (index >= 0)
                {
                    widgets[(size_t) index].value = entry.second;
                    applyWidgetOutput (index);
                }
            }

            targetValues.clear();
            lastFineTickMs = 0.0;
            fineMoved = true;
        }
        else
        {
            const double nowMs = juce::Time::getMillisecondCounterHiRes();
            const double dtMs = lastFineTickMs > 0.0
                                    ? juce::jlimit (5.0, 100.0, nowMs - lastFineTickMs)
                                    : 33.0;
            lastFineTickMs = nowMs;
            const double alpha = fineFaderAlpha (fineMode, dtMs);

            for (auto it = targetValues.begin(); it != targetValues.end();)
            {
                const int index = widgetIndex (it->first);

                if (index < 0)
                {
                    it = targetValues.erase (it);
                    continue;
                }

                auto& widget = widgets[(size_t) index];
                const float target = it->second;
                const float diff = target - widget.value;

                if (std::abs (diff) < 0.0015f)
                {
                    widget.value = target;
                    applyWidgetOutput (index);
                    it = targetValues.erase (it);
                }
                else
                {
                    widget.value = juce::jlimit (0.0f, 1.0f, widget.value + diff * (float) alpha);
                    applyWidgetOutput (index);
                    ++it;
                }

                fineMoved = true;
            }

            if (targetValues.empty())
                lastFineTickMs = 0.0;
        }
    }

    // touch-follow glow/ripple at the pointer/finger (Smooth, Smooth +, Smooth ++)
    if (touchFxWidget >= 0)
    {
        const int touchMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
        const double nowMs = juce::Time::getMillisecondCounterHiRes();

        if (touchMode < 3 || perfMode)
        {
            touchFxWidget = -1;
            touchFxDown = false;
        }
        else
        {
            if (touchFxDown && ! touchFxFromMouse)
            {
                const auto found = phoneTouchMs.find (touchFxWidget);
                if (found == phoneTouchMs.end()
                    || juce::Time::currentTimeMillis() - found->second > 320)
                {
                    touchFxDown = false;
                    touchFxEndMs = nowMs;
                }
            }

            if (! touchFxDown && touchFxEndMs > 0.0 && nowMs - touchFxEndMs > 520.0)
            {
                touchFxWidget = -1;
            }
            else
            {
                repaint (canvasArea);
            }
        }
    }

    // the display now follows the actual (already slewed) widget values directly
    for (const auto& widget : widgets)
        displayValues[widget.id] = widget.value;

    if (fineMoved)
        repaint (canvasArea);
    if (animating && ! AppConfig::get().animationsOn)
    {
        inspectorSlide = editMode ? 1.0f : 0.0f;
        animating = false;
        pressGlow = 0.0f;
        resized();
        repaint();
    }

    if (! AppConfig::get().animationsOn)
        pressGlow = 0.0f;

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

juce::Colour VisualView::widgetColour (const Widget& widget) const
{
    return widget.overrideColour != 0 ? juce::Colour (widget.overrideColour) : SCol::primary;
}

void VisualView::paintInspector (juce::Graphics& g)
{
    if (inspectorArea.isEmpty())
        return;

    const auto area = inspectorArea;

    g.setColour (SCol::panel);
    g.fillRect (area);
    g.setColour (SCol::background.withAlpha (0.30f));
    g.fillRect (area.getX() - 3, area.getY(), 3, area.getHeight());

    const int x = area.getX() + 18;
    const int w = 254;

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Inspector", x, 16, 240, 20, juce::Justification::centredLeft);

    auto* widget = findWidget (selectedWidget);

    juce::String subtitle = "No widget selected";

    if (widget != nullptr)
    {
        const juce::String typeName = widget->type == Widget::Type::knob ? "Knob"
                                    : widget->type == Widget::Type::button ? "Button"
                                    : widget->type == Widget::Type::label ? "Label" : "Fader";
        subtitle = typeName + "  " + kDot + "  " + widget->label;
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (subtitle, x, 44, 260, 18, juce::Justification::centredLeft);

    g.setFont (uiFont (12.5f));
    g.drawText ("Label", x, 86, 120, 18, juce::Justification::centredLeft);
    g.drawText ("Hardware CC", x, 148, 140, 18, juce::Justification::centredLeft);
    g.drawText ("Plugin parameter", x, 244, 180, 18, juce::Justification::centredLeft);

    // Hardware CC box: click to learn, right-click to clear
    {
        const auto r = ccRow.toFloat();
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (r, 8.0f);

        juce::String text = "Not mapped";

        if (widget != nullptr && engine.isCcLearning() && learnTarget == widget->id)
            text = "Move a hardware control...";
        else if (widget != nullptr && widget->cc >= 0)
            text = "CC " + juce::String (widget->cc) + "  " + kDot + "  channel " + juce::String (widget->channel);

        g.setColour ((widget != nullptr && widget->cc >= 0) ? SCol::text : SCol::muted);
        g.setFont (uiFont (13.0f));
        g.drawText (text, ccRow.reduced (8, 0), juce::Justification::centredLeft, true);
    }

    // Plugin parameter box
    if (! editMode)
    {
        const auto r = paramRow.toFloat();
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (r, 8.0f);

        juce::String text = "Not assigned";
        auto* node = widget != nullptr ? dynamic_cast<PluginNode*> (engine.findNode (widget->nodeId)) : nullptr;

        if (widget != nullptr && node != nullptr && widget->paramIndex >= 0)
            text = node->getParameterName (widget->paramIndex) + "  (" + node->getName() + ")";

        g.setColour ((node != nullptr && widget->paramIndex >= 0) ? SCol::text : SCol::muted);
        g.setFont (uiFont (13.0f));
        g.drawText (text, paramRow.reduced (8, 0), juce::Justification::centredLeft, true);
    }
    else
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("Device", x, 270, 140, 18, juce::Justification::centredLeft);
        g.drawText ("Parameter", x, 322, 140, 18, juce::Justification::centredLeft);
    }

    // Show on phone row with a pill switch
    {
        const bool on = widget != nullptr && widget->showOnPhone;
        g.setColour (SCol::text);
        g.setFont (uiFont (12.5f));
        g.drawText ("Send to phone controller", x, phoneRow.getY(), 210, phoneRow.getHeight(),
                    juce::Justification::centredLeft);

        const auto pill = juce::Rectangle<float> ((float) phoneRow.getRight() - 40.0f,
                                                  (float) phoneRow.getCentreY() - 10.0f, 40.0f, 20.0f);
        g.setColour (on ? SCol::primary : SCol::secondary);
        g.fillRoundedRectangle (pill, 10.0f);

        const float d = 16.0f;
        const float kx = on ? pill.getRight() - d - 2.0f : pill.getX() + 2.0f;
        g.setColour (on ? (Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013)) : SCol::muted);
        g.fillEllipse (kx, pill.getY() + 2.0f, d, d);
    }

    if (inspectorStatus.getText().isNotEmpty())
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText (inspectorStatus.getText(), x, area.getBottom() - 26, w, 18,
                    juce::Justification::centredLeft, true);
    }
}

void VisualView::paint (juce::Graphics& g)
{
    static bool logged = false; if (! logged) { logged = true; juce::Logger::writeToLog ("[surface] diag: VisualView::paint bg=" + SCol::bg.toString() + " widgets=" + juce::String ((int) widgets.size()) + " bounds=" + getBounds().toString()); }
    g.fillAll (SCol::bg);

    // the performance card
    const juce::Rectangle<float> card = cardArea.toFloat();
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (card, 10.0f);
    g.setColour (SCol::background.withAlpha (editMode ? 0.42f : 0.22f));
    g.fillRoundedRectangle (card.translated (0.0f, 3.0f).expanded (2.0f), 12.0f);

    if (AppConfig::get().keyboardVisible)
    {
        constexpr int keyboardBandHeight = 148;
        const int keyboardY = cardArea.getBottom() - 12 - keyboardBandHeight;
        const auto keyboardPanel = juce::Rectangle<float> ((float) cardArea.getX() + 16.0f,
                                                            (float) keyboardY,
                                                            (float) juce::jmax (0, cardArea.getWidth() - 32),
                                                            (float) keyboardBandHeight);
        drawSoftShadow (g, keyboardPanel, 10.0f);
        g.setColour (SCol::surface.withAlpha (0.55f));
        g.fillRoundedRectangle (keyboardPanel, 10.0f);
        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("8 OCTAVES", keyboardPanel.getX() + 132.0f, keyboardPanel.getY() + 1.0f,
                    110.0f, 18.0f, juce::Justification::centredLeft);
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Performance canvas", cardArea.getX() + 16, cardArea.getY() + 5, 300, 26, juce::Justification::centredLeft);

    {
        juce::Graphics::ScopedSaveState state (g);
        g.setOrigin (canvasArea.getPosition());
        g.reduceClipRegion (juce::Rectangle<int> (0, 0, canvasArea.getWidth(), canvasArea.getHeight()));

        const int paintFineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);

        for (const auto& widget : widgets)
        {
            auto displayWidget = widget;
            displayWidget.bounds.setX (juce::roundToInt ((float) widget.bounds.getX() * widgetScaleX()));
            displayWidget.bounds.setWidth (juce::jmax (24, juce::roundToInt ((float) widget.bounds.getWidth() * widgetScaleX())));
            paintWidget (g, displayWidget, editMode && widget.id == selectedWidget);

            if (! AppConfig::get().performanceMode && paintFineMode >= 3 && touchFxWidget == widget.id
                && (widget.type == Widget::Type::fader || widget.type == Widget::Type::knob))
            {
                const double nowMs = juce::Time::getMillisecondCounterHiRes();
                const float cx = (float) displayWidget.bounds.getX() + touchFxPoint.x * widgetScaleX();
                const float cy = (float) displayWidget.bounds.getY() + touchFxPoint.y;
                const auto tc = widgetColour (widget).brighter (0.4f);

                auto drawTouch = [&g, cx, cy, &tc] (float radius, float alpha)
                {
                    if (alpha <= 0.01f || radius <= 0.5f)
                        return;

                    g.setColour (tc.withAlpha (0.16f * alpha));
                    g.fillEllipse (cx - radius * 0.9f, cy - radius * 0.9f, radius * 1.8f, radius * 1.8f);
                    g.setColour (tc.withAlpha (0.82f * alpha));
                    g.drawEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 2.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.62f * alpha));
                    g.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
                };

                if (touchFxDown)
                {
                    const double age = std::fmod (juce::jmax (0.0, nowMs - touchFxStartMs), 650.0) / 650.0;
                    drawTouch (8.0f + 22.0f * (float) age, 1.0f - 0.45f * (float) age);
                    const double age2 = std::fmod (juce::jmax (0.0, nowMs - touchFxStartMs) + 325.0, 650.0) / 650.0;
                    drawTouch (6.0f + 16.0f * (float) age2, 0.55f * (1.0f - (float) age2));
                }
                else
                {
                    const float t = juce::jlimit (0.0f, 1.0f, (float) ((nowMs - touchFxEndMs) / 520.0));
                    drawTouch (18.0f + 16.0f * t, (1.0f - t) * (1.0f - t));
                }
            }
        }

        if (editMode && (guideX >= 0 || guideY >= 0))
        {
            g.setColour (SCol::primary.withAlpha (0.6f));

            if (guideX >= 0)
                g.fillRect (juce::roundToInt ((float) guideX * widgetScaleX()), 0, 1, canvasArea.getHeight());

            if (guideY >= 0)
                g.fillRect (0, guideY, canvasArea.getWidth(), 1);
        }
    }

    paintInspector (g);
}

void VisualView::paintWidget (juce::Graphics& g, const Widget& widget, bool selected)
{
    const auto colour = widgetColour (widget);
    const auto area = widget.bounds;

    float value = juce::jlimit (0.0f, 1.07f, widget.value);
    const int fineGlowMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const bool fineGlow = ! AppConfig::get().performanceMode && fineGlowMode >= 3
                          && targetValues.find (widget.id) != targetValues.end();
    const double glowSpeed = fineGlowMode == 3 ? 1.0 : (fineGlowMode == 4 ? 0.55 : 0.32);
    const double glowPhase = juce::Time::getMillisecondCounterHiRes() * 0.001 * 4.6 * glowSpeed;

    if (widget.type == Widget::Type::fader)
    {
        // wide liquid tank: no card hairline, the coloured fill itself is the fader
        const float pad = 8.0f;
        const float tankW = juce::jmax (16.0f, (float) area.getWidth() - pad * 2.0f);
        const float top = (float) area.getY() + 8.0f;
        const float trackH = juce::jmax (24.0f, (float) area.getHeight() - 8.0f - 44.0f);
        const auto tank = juce::Rectangle<float> ((float) area.getX() + pad, top, tankW, trackH);
        const float v = juce::jlimit (0.0f, 1.0f, value);
        const float topRadius = juce::jmin (5.0f, tankW * 0.5f);
        const float bottomRadius = juce::jmin (16.0f, tankW * 0.5f);

        juce::Path tankShape;
        tankShape.startNewSubPath (tank.getX() + topRadius, tank.getY());
        tankShape.lineTo (tank.getRight() - topRadius, tank.getY());
        tankShape.quadraticTo (tank.getRight(), tank.getY(), tank.getRight(), tank.getY() + topRadius);
        tankShape.lineTo (tank.getRight(), tank.getBottom() - bottomRadius);
        tankShape.quadraticTo (tank.getRight(), tank.getBottom(),
                               tank.getRight() - bottomRadius, tank.getBottom());
        tankShape.lineTo (tank.getX() + bottomRadius, tank.getBottom());
        tankShape.quadraticTo (tank.getX(), tank.getBottom(), tank.getX(), tank.getBottom() - bottomRadius);
        tankShape.lineTo (tank.getX(), tank.getY() + topRadius);
        tankShape.quadraticTo (tank.getX(), tank.getY(), tank.getX() + topRadius, tank.getY());
        tankShape.closeSubPath();

        g.setColour (SCol::secondary);
        g.fillPath (tankShape);

        if (v > 0.001f)
        {
            const float level = tank.getBottom() - v * tank.getHeight();
            const float crest = juce::jmin (6.0f, tankW * 0.12f);
            const float wave = fineGlow ? (float) std::sin (glowPhase) : 0.0f;
            const float wave2 = fineGlow ? (float) std::cos (glowPhase * 0.8) : 0.0f;
            const float amp = crest * (fineGlow ? (1.0f + 0.55f * wave) : 1.0f);
            const float skewA = 0.30f + (fineGlow ? 0.04f * wave2 : 0.0f);
            const float skewB = 0.30f - (fineGlow ? 0.04f * wave2 : 0.0f);
            juce::Path liquid;
            liquid.startNewSubPath (tank.getX(), tank.getBottom());
            liquid.lineTo (tank.getRight(), tank.getBottom());
            liquid.lineTo (tank.getRight(), level);
            liquid.cubicTo (tank.getRight() - tankW * skewA, level - amp * (1.0f + 0.15f * wave),
                            tank.getX() + tankW * skewB, level - amp * (1.0f - 0.15f * wave),
                            tank.getX(), level);
            liquid.closeSubPath();

            juce::Graphics::ScopedSaveState state (g);
            juce::Path clip;
            clip.addPath (tankShape);
            g.reduceClipRegion (clip);
            g.setColour (colour);
            g.fillPath (liquid);

            if (fineGlow)
            {
                const float pulse = 0.55f + 0.45f * (float) std::sin (glowPhase * 1.7f + 0.6f);
                g.setColour (colour.brighter (0.55f).withAlpha (0.24f + 0.34f * pulse));
                g.fillRoundedRectangle (tank.getX() + 1.0f, level - 3.0f, tank.getWidth() - 2.0f, 7.0f, 3.0f);
                g.setColour (juce::Colours::white.withAlpha (0.20f + 0.26f * pulse));
                g.fillRoundedRectangle (tank.getX() + tank.getWidth() * 0.24f, level + 2.0f,
                                        tank.getWidth() * 0.22f, 2.0f, 1.0f);
            }
        }

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText (widget.label, area.getX(), area.getBottom() - 40, area.getWidth(), 19,
                    juce::Justification::centred);
    }
    else if (widget.type == Widget::Type::knob)
    {
        const float size = juce::jmin (56.0f, (float) area.getWidth() - 8.0f,
                                       (float) area.getHeight() - 18.0f);
        const auto circle = juce::Rectangle<float> ((float) area.getCentreX() - size * 0.5f,
                                                    (float) area.getY() + 2.0f, size, size);
        const auto body = circle.reduced (1.0f);

        g.setColour (SCol::surface);
        g.fillEllipse (body);
        g.setColour (SCol::secondary);
        g.drawEllipse (body, 2.0f);

        const float radius = body.getWidth() * 0.5f;
        const float start = juce::MathConstants<float>::pi * 1.25f;
        const float sweep = juce::MathConstants<float>::pi * 1.5f;
        const float angle = start + juce::jlimit (0.0f, 1.0f, value) * sweep;

        if (juce::jlimit (0.0f, 1.0f, value) > 0.002f)
        {
            juce::Path arc;
            arc.addCentredArc (body.getCentreX(), body.getCentreY(), radius, radius, 0.0f,
                               start, angle, true);
            g.setColour (colour);
            g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved,
                                                     juce::PathStrokeType::rounded));
        }

        // straight indicator line inside the knob
        {
            const float r0 = radius * 0.30f;
            const float r1 = juce::jmax (r0 + 4.0f, radius - 8.0f);
            g.setColour (SCol::text);
            g.drawLine (juce::Line<float> (body.getCentreX() + std::sin (angle) * r0,
                                           body.getCentreY() - std::cos (angle) * r0,
                                           body.getCentreX() + std::sin (angle) * r1,
                                           body.getCentreY() - std::cos (angle) * r1), 2.0f);
        }

        if (fineGlow)
        {
            const float pulse = 0.5f + 0.5f * (float) std::sin (glowPhase * 1.7f);
            g.setColour (colour.brighter (0.5f).withAlpha (0.22f + 0.40f * pulse));
            g.drawEllipse (body.expanded (2.5f), 1.8f + 1.4f * pulse);
            g.setColour (juce::Colours::white.withAlpha (0.20f + 0.26f * pulse));
            g.drawEllipse (body.reduced (3.0f), 1.0f);
        }

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText (widget.label, area.getX(), area.getBottom() - 20, area.getWidth(), 20,
                    juce::Justification::centred);
    }
    else if (widget.type == Widget::Type::button)
    {
        const bool on = widget.value > 0.5f;
        const auto onColour = (widget.pairId >= 0 ? SCol::danger : colour).darker (0.22f);
        const float radius = juce::jmin (8.0f, (float) area.getHeight() * 0.5f);

        g.setColour (on ? onColour : SCol::surface);
        g.fillRoundedRectangle (area.toFloat(), radius);

        g.setColour (on ? (Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013)) : SCol::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (widget.label, area.reduced (6, 0), juce::Justification::centred);
    }
    else
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f));
        g.drawText (widget.label, area, juce::Justification::centredLeft);
    }

    if (selected)
    {
        g.setColour (SCol::primary.withAlpha (0.16f));
        g.fillRoundedRectangle (area.toFloat().expanded (3.0f), 10.0f);
        g.setColour (SCol::primary);
        g.fillRect (area.getRight() - 10, area.getBottom() - 10, 10, 10);
    }

    if (editMode && selectedWidget >= 0 && widget.id == selectedWidget
        && (engine.isCcLearning() || engine.isParameterLearning()))
    {
        g.setColour (SCol::primary.withAlpha (0.7f));
        g.drawRoundedRectangle (area.toFloat().expanded (4.0f), 10.0f, 2.0f);
    }
}

void VisualView::chooseWidgetColour()
{
    auto* widget = findWidget (selectedWidget);

    if (widget == nullptr)
        return;

    const bool has = widget->overrideColour != 0;
    const auto current = has ? juce::Colour (widget->overrideColour) : SCol::primary;
    juce::Component::SafePointer<VisualView> safe (this);
    const int id = widget->id;

    showColourOverrideDialog (this, current, has,
                              [safe, id] (juce::Colour c, bool useTheme)
    {
        if (safe == nullptr)
            return;

        if (auto* w = safe->findWidget (id))
        {
            w->overrideColour = useTheme ? 0u : c.getARGB();
            safe->saveLayout();
            safe->repaint();
        }
    });
}

void VisualView::resized()
{
    const int W = juce::jmax (400, getWidth());
    const int H = juce::jmax (300, getHeight());
    const int inspectorWidth = inspectorOpen ? juce::jlimit (250, 290, juce::roundToInt ((float) W * 0.28f)) : 0;

    inspectorArea = inspectorOpen ? juce::Rectangle<int> (W - inspectorWidth, 0, inspectorWidth, H)
                                  : juce::Rectangle<int>();

    const int cardRight = (inspectorOpen ? inspectorArea.getX() : W) - 16;
    cardArea = { 16, 10, juce::jmax (360, cardRight - 16), juce::jmax (360, H - 20) };

    // all add buttons live together in the card header, visible only while editing
    {
        int bx = cardArea.getRight() - 8;

        auto place = [&bx, this] (juce::Component& c, int w)
        {
            bx -= w;
            c.setBounds (bx, cardArea.getY() + 6, w, 26);
            bx -= 8;
        };

        place (inspectorButton, 92);
        place (editButton, 84);
        place (panicButton, 84);
        place (fineButton, 150);

        if (editMode)
        {
            place (addLabelButton, 84);
            place (addButtonButton, 84);
            place (addKnobButton, 84);
            place (addFaderButton, 84);
        }
    }

    editButton.setToggleState (editMode, juce::dontSendNotification);
    inspectorButton.setToggleState (inspectorOpen, juce::dontSendNotification);

    constexpr int keyboardBandHeight = 148;
    const int keyboardY = cardArea.getBottom() - 12 - keyboardBandHeight;
    const int canvasY = cardArea.getY() + 42;
    const int canvasBottom = AppConfig::get().keyboardVisible
                           ? keyboardY : cardArea.getBottom() - 12;
    const int canvasHeight = juce::jmax (120, juce::jmin (620, canvasBottom - canvasY - 8));
    canvasArea = { cardArea.getX() + 16, canvasY,
                   juce::jmax (200, cardArea.getWidth() - 32), canvasHeight };

    const bool showKeyboard = AppConfig::get().keyboardVisible
                           && keyboard != nullptr
                           && keyboardY - canvasY >= 128;

    juce::Component* keyboardControls[] { &pitchLabel, &modLabel, &pitch, &mod, &octaveDown, &octaveUp };
    for (auto* control : keyboardControls)
        control->setVisible (showKeyboard);

    if (keyboard != nullptr)
    {
        keyboard->setVisible (showKeyboard);

        if (showKeyboard)
        {
            const int x0 = canvasArea.getX() + 4;
            const int labelY = keyboardY + 4;
            const int controlY = keyboardY + 20;

            pitchLabel.setBounds (x0, labelY, 30, 16);
            pitch.setBounds (x0 + 5, controlY, 20, keyboardBandHeight - 28);
            modLabel.setBounds (x0 + 30, labelY, 32, 16);
            mod.setBounds (x0 + 36, controlY, 20, keyboardBandHeight - 28);

            octaveDown.setBounds (x0 + 64, keyboardY + 28, 54, 25);
            octaveUp.setBounds (x0 + 64, keyboardY + 64, 54, 25);

            const int kbX = x0 + 126;
            const int kbW = juce::jmax (120, canvasArea.getRight() - kbX);
            keyboard->setBounds (kbX, keyboardY + 20, kbW, keyboardBandHeight - 32);
            keyboard->setKeyWidth (juce::jmax (1.0f, (float) kbW / 56.0f));
        }
    }

    const int ix = inspectorArea.isEmpty() ? 808 : inspectorArea.getX() + 18;

    labelRow = { ix, 106, 254, 30 };
    ccRow = { ix, 168, 254, 30 };
    paramRow = { ix, 338, 254, 30 };
    phoneRow = { ix, 408, 254, 30 };
    deviceRow = { ix, 286, 254, 28 };

    labelEditor.setBounds (labelRow);
    deviceBox.setBounds (deviceRow);
    parameterBox.setBounds (paramRow);
    midiLearn.setBounds (ix, 204, 78, 26);
    quickLearn.setBounds (ix + 86, 204, 90, 26);
    midiClear.setBounds (ix + 184, 204, 70, 26);
    paramLearn.setBounds (ix, 372, 122, 26);
    paramClear.setBounds (ix + 132, 372, 122, 26);
    colourPickerButton.setBounds (ix, 448, 254, 26);
    duplicateWidget.setBounds (ix, 486, 122, 26);
    deleteWidget.setBounds (ix + 132, 486, 122, 26);
    toggleMode.setBounds (ix, 520, 254, 24);

    if (! layoutLoaded && canvasArea.getWidth() > 100)
    {
        makeDefaultWidgets();
        layoutLoaded = true;
    }
}
void VisualView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();

    if (! editMode)
    {
        if (auto* widget = findWidget (selectedWidget))
        {
            if (ccRow.contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu() || e.mods.isRightButtonDown())
                {
                    widget->cc = -1;
                    widget->channel = 1;
                    if (widget->nodeId >= 0 && widget->paramIndex >= 0)
                        engine.clearCcMapping (widget->nodeId, widget->paramIndex);
                    saveLayout();
                }
                else if (widget->nodeId >= 0 && widget->paramIndex >= 0)
                {
                    if (engine.beginCcLearn (widget->nodeId, widget->paramIndex))
                    {
                        learnTarget = widget->id;
                        learnNodeId = widget->nodeId;
                        quickLearning = false;
                        learnStartedMs = juce::Time::getMillisecondCounterHiRes();
                        inspectorStatus.setText ("Move a hardware control...", juce::dontSendNotification);
                    }
                }
                updateInspector();
                repaint();
                return;
            }

            if (phoneRow.contains (e.getPosition()))
            {
                widget->showOnPhone = ! widget->showOnPhone;
                saveLayout();
                repaint();
                return;
            }
        }
    }

    if (! canvasArea.contains (e.getPosition()))
        return;

    const auto local = toWidgetCoordinates (e.getPosition() - canvasArea.getPosition());
    const int hit = widgetAt (e.getPosition() - canvasArea.getPosition());

    if (editMode)
    {
        selectedWidget = hit;
        updateInspector();

        if (e.mods.isPopupMenu() || e.mods.isRightButtonDown())
        {
            juce::PopupMenu menu;
            const int targetId = hit;

            if (hit >= 0)
            {
                menu.addItem (1, "Duplicate");
                menu.addItem (2, "Reset colour");
                menu.addSeparator();
                menu.addItem (3, "Delete");
            }
            else
            {
                menu.addItem (4, "Reset layout to defaults...");
            }

            juce::Component::SafePointer<VisualView> safe (this);
            menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                                [safe, targetId] (int result)
            {
                if (safe == nullptr)
                    return;

                safe->selectedWidget = targetId;

                if (result == 1)
                    safe->duplicateWidget.triggerClick();
                else if (result == 2)
                {
                    if (auto* widget = safe->findWidget (targetId))
                    {
                        widget->overrideColour = 0;
                        safe->saveLayout();
                        safe->repaint();
                    }
                }
                else if (result == 3)
                    safe->removeSelectedWidget();
                else if (result == 4
                         && juce::NativeMessageBox::showOkCancelBox (
                                juce::MessageBoxIconType::WarningIcon,
                                "Reset Visual layout",
                                "Replace the current widget layout with the default faders, buttons and knobs?",
                                safe.getComponent(), nullptr))
                    safe->resetWidgets();
            });

            repaint();
            return;
        }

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
    updateInspector();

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
            const float position = (float) local.getY() - (float) widget->bounds.getY() - 14.0f;
            const float height = (float) juce::jmax (1, widget->bounds.getHeight() - 62);
            setWidgetValue (index, 1.0f - position / height);
        }
        else if (widget->type == Widget::Type::knob)
        {
            dragStartValue = widget->value;
            dragStart = local;
        }

        if ((widget->type == Widget::Type::fader || widget->type == Widget::Type::knob)
            && AppConfig::get().fineFaders >= 3)
        {
            touchFxWidget = widget->id;
            touchFxPoint = { (float) (local.x - widget->bounds.getX()),
                             (float) (local.y - widget->bounds.getY()) };
            touchFxStartMs = juce::Time::getMillisecondCounterHiRes();
            touchFxEndMs = 0.0;
            touchFxDown = true;
            touchFxFromMouse = true;
        }
    }

    repaint();
}

void VisualView::mouseDrag (const juce::MouseEvent& e)
{
    const auto local = toWidgetCoordinates (e.getPosition() - canvasArea.getPosition());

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

                const int logicalCanvasWidth = juce::roundToInt ((float) canvasArea.getWidth() / widgetScaleX());
                position.x = snap (juce::jlimit (0, juce::jmax (0, logicalCanvasWidth - widget->bounds.getWidth()),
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

    if (touchFxWidget == widget->id && touchFxDown && touchFxFromMouse)
    {
        touchFxPoint = { (float) (local.x - widget->bounds.getX()),
                         (float) (local.y - widget->bounds.getY()) };
        repaint (canvasArea);
    }

    const int index = (int) (std::find_if (widgets.begin(), widgets.end(),
                                           [this] (const Widget& w) { return w.id == draggingWidget; })
                              - widgets.begin());

    if (widget->type == Widget::Type::fader)
    {
        const float position = (float) local.getY() - (float) widget->bounds.getY() - 14.0f;
        const float height = (float) juce::jmax (1, widget->bounds.getHeight() - 62);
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

    if (touchFxDown && touchFxWidget >= 0 && touchFxFromMouse)
    {
        touchFxDown = false;
        touchFxEndMs = juce::Time::getMillisecondCounterHiRes();
        repaint (canvasArea);
    }

    if (pressedWidget >= 0)
    {
        pressedWidget = -1;
        pressGlow = AppConfig::get().animationsOn ? 1.0f : 0.0f;

        if (pressGlow > 0.0f && ! animating)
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
    const auto code = key.getKeyCode();
    const bool arrowLeft = code == juce::KeyPress::leftKey;
    const bool arrowRight = code == juce::KeyPress::rightKey;
    const bool arrowUp = code == juce::KeyPress::upKey;
    const bool arrowDown = code == juce::KeyPress::downKey;

    if (arrowLeft || arrowRight || arrowUp || arrowDown)
    {
        if (selectedWidget < 0 && editMode && ! widgets.empty())
        {
            selectedWidget = widgets.front().id;
            updateInspector();
        }

        const int index = widgetIndex (selectedWidget);
        if (index >= 0)
        {
            auto& widget = widgets[(size_t) index];

            if (editMode)
            {
                const int step = key.getModifiers().isShiftDown() ? 10 : 1;
                const int dx = (arrowLeft ? -step : 0) + (arrowRight ? step : 0);
                const int dy = (arrowUp ? -step : 0) + (arrowDown ? step : 0);
                const int logicalWidth = juce::roundToInt ((float) canvasArea.getWidth() / widgetScaleX());
                const int maxX = juce::jmax (0, logicalWidth - widget.bounds.getWidth());
                const int maxY = juce::jmax (0, canvasArea.getHeight() - widget.bounds.getHeight());
                widget.bounds.setPosition (juce::jlimit (0, maxX, widget.bounds.getX() + dx),
                                           juce::jlimit (0, maxY, widget.bounds.getY() + dy));
                saveLayout();
                repaint();
                return true;
            }

            if (widget.type == Widget::Type::button)
            {
                const float value = arrowLeft || arrowDown ? 0.0f : 1.0f;
                setWidgetValue (index, value);
                if (widget.pairId >= 0)
                    applyPairMute (widget);
                saveLayout();
                return true;
            }

            if (widget.type == Widget::Type::fader || widget.type == Widget::Type::knob)
            {
                const float step = key.getModifiers().isShiftDown() ? 0.01f : 0.05f;
                const float delta = (arrowUp || arrowRight) ? step : -step;
                setWidgetValue (index, widget.value + delta);
                saveLayout();
                return true;
            }
        }
    }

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
    setOpaque (false);

    search.setFont (uiFont (13.0f));
    search.setTextToShowWhenEmpty ("Search plugins", SCol::muted);
    search.setColour (juce::TextEditor::backgroundColourId, SCol::surface);
    search.setColour (juce::TextEditor::outlineColourId, SCol::border);
    search.setColour (juce::TextEditor::focusedOutlineColourId, SCol::primary);
    search.setColour (juce::TextEditor::textColourId, SCol::text);
    search.onTextChange = [this] { rebuild(); };
    search.onReturnKey = [this]
    {
        const int row = list.getSelectedRow();

        if (row >= 0 || ! filtered.empty())
            addRow (row >= 0 ? row : 0);
    };
    search.onEscapeKey = [this]
    {
        if (onClose)
            onClose();
    };
    addAndMakeVisible (search);

    static const char* filterNames[4] { "All", "Favourites", "Instruments", "Effects" };

    for (int i = 0; i < 4; ++i)
    {
        filters[i].setButtonText (filterNames[i]);
        filters[i].setClickingTogglesState (true);
        filters[i].setRadioGroupId (7711);
        filters[i].getProperties().set ("customOn", true);
        filters[i].setColour (juce::TextButton::buttonColourId, SCol::surface);
        filters[i].setColour (juce::TextButton::buttonOnColourId, SCol::primary);
        filters[i].onClick = [this, i] { setFilter (i); };
        addAndMakeVisible (filters[i]);
    }

    filters[0].setToggleState (true, juce::dontSendNotification);

    list.setModel (this);
    list.setRowHeight (34);
    list.setColour (juce::ListBox::backgroundColourId, SCol::surface);
    list.setColour (juce::ListBox::outlineColourId, SCol::border);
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
    setFilter (activeFilter);
    setVisible (true);
    toFront (true);
    search.grabKeyboardFocus();
}

void DeviceBrowser::setFilter (int newFilter)
{
    activeFilter = juce::jlimit (0, 3, newFilter);

    for (int i = 0; i < 4; ++i)
        filters[i].setToggleState (i == activeFilter, juce::dontSendNotification);

    rebuild();
}

bool DeviceBrowser::isFavourite (const juce::PluginDescription& description) const
{
    const auto id = description.createIdentifierString();
    return AppConfig::get().favouritePlugins.contains ("|" + id + "|");
}

void DeviceBrowser::toggleFavourite (const juce::PluginDescription& description)
{
    auto& favs = AppConfig::get().favouritePlugins;
    const auto id = description.createIdentifierString();
    const auto token = "|" + id + "|";

    if (favs.contains (token))
        favs = favs.replace (token, "|");
    else
        favs += token;

    AppConfig::get().save();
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

        if (activeFilter == 1 && ! isFavourite (types[i]))
            continue;

        if (activeFilter == 2 && ! types[i].isInstrument)
            continue;

        if (activeFilter == 3 && types[i].isInstrument)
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

    if (rowIsSelected)
    {
        g.setColour (SCol::primary.withAlpha (0.10f));
        g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, 2.0f, (float) width - 8.0f, (float) height - 4.0f), 6.0f);
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText (description.name, 14, 0, 300, height, juce::Justification::centredLeft, true);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (description.isInstrument ? "Instrument" : "Effect", 330, 0, 140, height,
                juce::Justification::centredLeft, true);
    g.drawText (description.pluginFormatName, 470, 0, 60, height,
                juce::Justification::centredLeft, true);

    // star
    g.setColour (isFavourite (description) ? SCol::tertiary : SCol::muted.withAlpha (0.6f));
    g.setFont (uiFont (13.0f, true));
    g.drawText (isFavourite (description) ? juce::String ("*") : kDot, width - 104, 0, 26, height,
                juce::Justification::centred);

    // Add button
    const auto addRect = juce::Rectangle<float> ((float) width - 72.0f, (float) height * 0.5f - 12.0f, 60.0f, 24.0f);
    g.setColour (rowIsSelected ? SCol::primary : SCol::surface);
    g.fillRoundedRectangle (addRect, 8.0f);
    g.setColour (rowIsSelected ? (Theme::isLight() ? juce::Colours::white : juce::Colour (0xff0d1013)) : SCol::text);
    g.drawLine (addRect.getCentreX() - 5.0f, addRect.getCentreY(),
                addRect.getCentreX() + 5.0f, addRect.getCentreY(), 1.8f);
    g.drawLine (addRect.getCentreX(), addRect.getCentreY() - 5.0f,
                addRect.getCentreX(), addRect.getCentreY() + 5.0f, 1.8f);
}

void DeviceBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) filtered.size()))
        return;

    const int width = list.getWidth() - 24;   // scrollbar allowance, close to the row width

    if (e.x >= width - 80 && e.x <= width - 4)
        addRow (row);
    else if (e.x >= width - 122 && e.x < width - 84)
    {
        toggleFavourite (types[filtered[(size_t) row]]);
        rebuild();
    }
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
    g.fillAll (juce::Colours::black.withAlpha (0.45f));

    const auto panel = panelBounds.toFloat();
    g.setColour (SCol::background.withAlpha (0.38f));
    g.fillRoundedRectangle (panel.expanded (8.0f).translated (0.0f, 10.0f), 16.0f);
    g.setColour (SCol::surface);
    g.fillRoundedRectangle (panel, 12.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Add plugin", panelBounds.getX() + 32, panelBounds.getY() + 18, 300, 26,
                juce::Justification::centredLeft);

    const juce::String footer = juce::String (filtered.size()) + " plugins  " + kDot + "  "
                                + juce::String (types.size()) + " scanned";
    g.setColour (SCol::muted);
    g.setFont (uiFont (11.5f));
    g.drawText (footer, panelBounds.getX() + 32, panelBounds.getBottom() - 34, 400, 20,
                juce::Justification::centredLeft);
}

void DeviceBrowser::resized()
{
    const int panelW = juce::jmin (880, juce::jmax (520, getWidth() - 64));
    const int panelH = juce::jmin (470, juce::jmax (360, getHeight() - 64));
    panelBounds = getLocalBounds().withSizeKeepingCentre (panelW, panelH);

    const int x = panelBounds.getX() + 32;
    const int w = panelBounds.getWidth() - 64;

    search.setBounds (x, panelBounds.getY() + 56, w, 34);

    int fx = x;
    for (int i = 0; i < 4; ++i)
    {
        filters[i].setBounds (fx, panelBounds.getY() + 104, i == 1 ? 96 : 82, 26);
        fx += (i == 1 ? 96 : 82) + 6;
    }

    list.setBounds (x, panelBounds.getY() + 146, w, panelBounds.getHeight() - 146 - 52);
    closeButton.setBounds (panelBounds.getRight() - 120, panelBounds.getBottom() - 40, 88, 28);
    scanButton.setBounds (panelBounds.getRight() - 230, panelBounds.getBottom() - 40, 100, 28);
}

void DeviceBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! panelBounds.contains (e.getPosition()))
        if (onClose)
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
      pluginEditor (editor),
      placementKey (name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_()"))
{
    setUsingNativeTitleBar (true);
    setContentOwned (editor, true);
    naturalEditorWidth = editor != nullptr ? editor->getWidth() : 0;
    naturalEditorHeight = editor != nullptr ? editor->getHeight() : 0;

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

    if (fitToScreen && pluginEditor != nullptr)
    {
        appliedEditorScale = fitScaleForCurrentDisplay();
        pluginEditor->setScaleFactor (appliedEditorScale);
    }

    // Scale only oversized plugin editors; never force DocumentWindow to resize
    // plugin content, which can loop for editors that enforce their own size.
    const int width = getWidth();
    const int height = getHeight();

    int x = centreIfUnplaced ? area.getCentreX() - width / 2 : getX();
    int y = centreIfUnplaced ? area.getY() + 20 : getY();

    x = juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - width), x);
    y = juce::jlimit (area.getY(), juce::jmax (area.getY(), area.getBottom() - 60), y);

    setTopLeftPosition (x, y);   // position only: no resize, no constrainer

    if (width > area.getWidth() || height > area.getHeight())
        juce::Logger::writeToLog ("[surface] plugin window " + juce::String (width) + "x"
                                  + juce::String (height) + " still exceeds the work area "
                                  + area.toString());
}

float PluginWindow::fitScaleForCurrentDisplay() const
{
    auto& displays = juce::Desktop::getInstance().getDisplays();
    auto* display = displays.getDisplayForRect (getBounds());

    if (display == nullptr)
        display = displays.getDisplayForPoint (juce::Desktop::getInstance().getMousePosition());

    if (display == nullptr)
        display = displays.getPrimaryDisplay();

    if (display == nullptr || naturalEditorWidth <= 0 || naturalEditorHeight <= 0)
        return 1.0f;

    const auto area = display->userBounds.toNearestInt();
    const float availableWidth = (float) juce::jmax (1, area.getWidth() - 24);
    const float availableHeight = (float) juce::jmax (1, area.getHeight() - 72);
    const float scale = juce::jmin (availableWidth / (float) naturalEditorWidth,
                                    availableHeight / (float) naturalEditorHeight);
    return juce::jlimit (0.25f, 1.0f, scale);
}

void PluginWindow::setFitToScreen (bool shouldFit)
{
    fitToScreen = shouldFit;

    if (pluginEditor != nullptr)
    {
        appliedEditorScale = shouldFit ? fitScaleForCurrentDisplay() : 1.0f;
        pluginEditor->setScaleFactor (appliedEditorScale);
    }

    clampInsideWorkArea();
}

//==============================================================================
namespace
{
const char* settingsSectionTitle (int s)
{
    static const char* names[9] { "Audio", "MIDI", "Routing", "Plugins", "Appearance",
                                  "Session", "Shortcuts", "About", "Connect phone" };
    return names[juce::jlimit (0, 8, s)];
}

const char* settingsSectionBlurb (int s)
{
    static const char* lines[9]
    {
        "Choose the device and buffer used for playback.",
        "MIDI inputs, channel filter and hardware CC mappings.",
        "Which MIDI channel feeds which device.",
        "Scan folders and the scanned plugin list.",
        "Colours, theme and motion.",
        "Save, load and reopen sessions.",
        "Keyboard shortcuts.",
        "Version, logs and data folders.",
        "Pair the MIDI Surface phone app with this PC over your local Wi-Fi."
    };
    return lines[juce::jlimit (0, 8, s)];
}
} // namespace

void ShortcutsPanel::paint (juce::Graphics& g)
{
    struct Shortcut
    {
        const char* action;
        const char* keys;
    };

    const Shortcut groups[][8] {
        { { "Save", "Ctrl + S" }, { "Save as", "Ctrl + Shift + S" }, { "Open session", "Ctrl + O" },
          { "New session", "Ctrl + N" }, { "Quit", "Ctrl + Q" } },
        { { "Visual", "Ctrl + 1" }, { "Mix", "Ctrl + 2" }, { "Wiring", "Ctrl + 3" },
          { "Settings", "Ctrl + 4" }, { "Next / previous workspace", "Ctrl + ← / →" },
          { "On-screen piano", "Ctrl + K" }, { "Help", "F1 or ?" } },
        { { "Add plugin", "Ctrl + P" }, { "Edit layout", "Ctrl + E" }, { "Duplicate node", "Ctrl + D" },
          { "Metronome", "Space" }, { "Move selected widget", "Arrow keys in Edit" },
          { "Adjust selected control", "Arrow keys" }, { "Fine value adjustment", "Shift + arrows" },
          { "Close overlay / exit edit", "Escape" } }
    };
    const char* headings[] { "SESSIONS", "WORKSPACES", "CONTROLS" };
    const int itemCounts[] { 5, 7, 8 };
    const float gap = 14.0f;
    const float cardWidth = (getWidth() - gap * 2.0f) / 3.0f;
    const float cardHeight = (float) getHeight();

    for (int group = 0; group < 3; ++group)
    {
        const float x = group * (cardWidth + gap);
        juce::Rectangle<float> card (x, 0.0f, cardWidth, cardHeight);
        g.setColour (SCol::surface);
        g.fillRoundedRectangle (card, 14.0f);
        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (headings[group], card.reduced (16.0f).removeFromTop (34.0f),
                    juce::Justification::centredLeft);

        float y = 54.0f;
        for (int item = 0; item < itemCounts[group]; ++item)
        {
            const auto& shortcut = groups[group][item];
            const float availableWidth = cardWidth - 32.0f;
            const float keyWidth = juce::jmin (125.0f,
                (float) juce::GlyphArrangement::getStringWidth (uiFont (9.5f, true), juce::String (shortcut.keys)) + 16.0f);
            const juce::Rectangle<float> key (x + cardWidth - 16.0f - keyWidth,
                                              y + 7.0f, keyWidth, 26.0f);

            g.setColour (SCol::text);
            g.setFont (uiFont (11.5f));
            g.drawText (shortcut.action, (int) x + 16, (int) y, (int) (availableWidth - keyWidth - 8.0f), 40,
                        juce::Justification::centredLeft, true);
            g.setColour (SCol::bg);
            g.fillRoundedRectangle (key, 7.0f);
            g.setColour (SCol::muted);
            g.setFont (uiFont (9.5f, true));
            g.drawText (shortcut.keys, key.toNearestInt(), juce::Justification::centred);
            y += 52.0f;
        }
    }
}

SettingsView::SettingsView (Engine& e)
    : engine (e), audio (e.deviceManager(), 0, 2, 0, 2, false, false, true, false)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);

    // the sub-navigation is painted and hit-tested by this component itself
    for (int i = 0; i < numSections; ++i)
        nav[i].setVisible (false);

    // audio ----------------------------------------------------------------
    addChildComponent (audio);
    audioHint.setText ("", juce::dontSendNotification);
    audioHint.setVisible (false);
    audioHint.setFont (uiFont (12.0f));
    audioHint.setColour (juce::Label::textColourId, SCol::muted);
    addChildComponent (audioHint);

    // midi -----------------------------------------------------------------
    for (int i = 0; i <= 16; ++i)
        midiChannel.addItem (i == 0 ? "All channels" : "Channel " + juce::String (i), i + 1);
    midiChannel.onChange = [this]
    {
        const int channel = juce::jmax (0, midiChannel.getSelectedId() - 1);
        engine.setMidiChannelFilter (channel);
        AppConfig::get().midiChannelFilter = channel;
        AppConfig::get().save();
    };
    addChildComponent (midiChannel);

    for (int v = -24; v <= 24; ++v)
        midiTranspose.addItem ((v > 0 ? "+" : "") + juce::String (v), v + 25);
    midiTranspose.onChange = [this]
    {
        const int semis = midiTranspose.getSelectedId() - 25;
        engine.setMidiTranspose (semis);
        AppConfig::get().midiTranspose = semis;
        AppConfig::get().save();
    };
    addChildComponent (midiTranspose);

    midiVelocity.addItem ("Normal", 1);
    midiVelocity.addItem ("Soft", 2);
    midiVelocity.addItem ("Hard", 3);
    midiVelocity.onChange = [this]
    {
        const int curve = juce::jmax (0, midiVelocity.getSelectedId() - 1);
        engine.setVelocityCurve (curve);
        AppConfig::get().velocityCurve = curve;
        AppConfig::get().save();
    };
    addChildComponent (midiVelocity);

    midiRefresh.onClick = [this] { rebuildMidiInputs(); };
    addChildComponent (midiRefresh);

    autoMidiInputs.setClickingTogglesState (true);
    autoMidiInputs.onClick = [this]
    {
        engine.setAutoEnableMidiInputs (autoMidiInputs.getToggleState());
        AppConfig::get().autoEnableMidiInputs = autoMidiInputs.getToggleState();
        AppConfig::get().save();
    };
    addChildComponent (autoMidiInputs);
    autoMidiInputs.setTooltip ("When enabled, newly available MIDI inputs are activated automatically the next time Surface starts.");

    panicButton.setColour (juce::TextButton::buttonColourId, SCol::danger);
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    panicButton.getProperties().set ("keepColour", true);
    panicButton.onClick = [this] { engine.panic(); };
    addChildComponent (panicButton);

    clearMidiMappings.onClick = [this]
    {
        if (! juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::WarningIcon,
                                                       "Clear MIDI mappings",
                                                       "Remove every hardware CC mapping? This cannot be undone.",
                                                       this, nullptr))
            return;

        engine.clearAllCcMappings();
        refresh();
    };
    addChildComponent (clearMidiMappings);

    midiMonitor.setFont (uiFont (11.0f));
    midiMonitor.setColour (juce::Label::textColourId, SCol::muted);
    midiMonitor.setJustificationType (juce::Justification::topLeft);
    midiMonitor.setVisible (false);
    addChildComponent (midiMonitor);

    midiMapInfo.setFont (uiFont (11.0f));
    midiMapInfo.setColour (juce::Label::textColourId, SCol::muted);
    midiMapInfo.setJustificationType (juce::Justification::topLeft);
    addChildComponent (midiMapInfo);

    midiHint.setVisible (false);
    addChildComponent (midiHint);

    // routing --------------------------------------------------------------
    routing = std::make_unique<PartsView> (engine);
    addChildComponent (*routing);

    // plugins --------------------------------------------------------------
    pluginInfo.setFont (uiFont (12.5f));
    pluginInfo.setColour (juce::Label::textColourId, SCol::muted);
    addChildComponent (pluginInfo);

    scan.onClick = [this]
    {
        if (engine.isScanning())
            return;

        scan.setEnabled (false);
        juce::Component::SafePointer<SettingsView> safe (this);

        engine.scanPlugins ([safe]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe == nullptr)
                    return;

                safe->scan.setEnabled (true);
                safe->refresh();
            });
        });
    };
    addChildComponent (scan);

    clearPlugins.onClick = [this]
    {
        if (! juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::WarningIcon,
                                                       "Clear plugin list",
                                                       "Forget every scanned plugin? Plugin files are not deleted; run Scan to rebuild the list.",
                                                       this, nullptr))
            return;

        engine.knownPlugins().clear();
        engine.saveKnownPlugins();
        refresh();
    };
    addChildComponent (clearPlugins);

    scanAtLaunch.setClickingTogglesState (true);
    scanAtLaunch.onClick = [this]
    {
        AppConfig::get().scanAtStartup = scanAtLaunch.getToggleState();
        AppConfig::get().save();
    };
    addChildComponent (scanAtLaunch);
    scanAtLaunch.setTooltip ("Scans configured plugin folders each time Surface starts. Turn this off to reduce startup time.");

    pluginOnTop.setClickingTogglesState (true);
    pluginOnTop.onClick = [this]
    {
        AppConfig::get().pluginWindowsOnTop = pluginOnTop.getToggleState();
        AppConfig::get().save();

        if (onPluginOnTopChanged)
            onPluginOnTopChanged();
    };
    addChildComponent (pluginOnTop);
    pluginOnTop.setTooltip ("Keeps plugin editor windows above the Surface window.");

    fitPluginWindows.setClickingTogglesState (true);
    fitPluginWindows.onClick = [this]
    {
        AppConfig::get().fitPluginWindows = fitPluginWindows.getToggleState();
        AppConfig::get().save();

        if (onPluginFitChanged)
            onPluginFitChanged();
    };
    fitPluginWindows.setTooltip ("Only reduces editors that exceed the current display's usable area.");
    addChildComponent (fitPluginWindows);

    pluginPathBox.onChange = [this] {};
    addChildComponent (pluginPathBox);

    addPluginPath.onClick = [this]
    {
        pathChooser = std::make_shared<juce::FileChooser> ("Choose a plugin folder",
                                                           juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        juce::Component::SafePointer<SettingsView> safe (this);

        pathChooser->launchAsync (juce::FileBrowserComponent::openMode
                                      | juce::FileBrowserComponent::canSelectDirectories,
                                  [safe] (const juce::FileChooser& chooser)
        {
            const auto folder = chooser.getResult();

            if (safe != nullptr && folder.isDirectory())
            {
                safe->engine.addPluginSearchPath (folder);
                safe->rebuildPluginPaths();
            }
        });
    };
    addChildComponent (addPluginPath);

    removePluginPath.onClick = [this]
    {
        const int index = pluginPathBox.getSelectedItemIndex();

        if (index >= 0 && index < engine.getExtraPluginPaths().size())
        {
            engine.removePluginSearchPath (index);
            rebuildPluginPaths();
        }
    };
    addChildComponent (removePluginPath);

    // appearance -----------------------------------------------------------
    lightModeToggle.setClickingTogglesState (true);
    lightModeToggle.onClick = [this]
    {
        AppConfig::get().lightMode = lightModeToggle.getToggleState();
        AppConfig::get().save();
        applyAppearance();
    };
    lightModeToggle.setTooltip ("Switches the app surfaces and Windows titlebar between light and dark.");
    addChildComponent (lightModeToggle);

    animationsToggle.setClickingTogglesState (true);
    animationsToggle.onClick = [this]
    {
        AppConfig::get().animationsOn = animationsToggle.getToggleState();
        AppConfig::get().save();
    };
    animationsToggle.setButtonText ("Interface transitions and motion");
    animationsToggle.setTooltip ("Turn off nonessential movement for reduced motion.");
    addChildComponent (animationsToggle);

    hoverHintsToggle.setClickingTogglesState (true);
    hoverHintsToggle.setToggleState (AppConfig::get().showHoverHints, juce::dontSendNotification);
    hoverHintsToggle.onClick = [this]
    {
        AppConfig::get().showHoverHints = hoverHintsToggle.getToggleState();
        AppConfig::get().save();
    };
    hoverHintsToggle.setTooltip ("Show a short explanation for the control under your pointer in the bottom status bar.");
    addChildComponent (hoverHintsToggle);

    for (int r = 0; r < Theme::numRoles; ++r)
    {
        roleSwatch[r].getProperties().set ("keepColour", true);
        roleSwatch[r].getProperties().set ("noBorder", true);
        roleSwatch[r].onClick = [this, r]
        {
            const bool light = Theme::isLight();
            const auto current = Theme::colourFor (light, r);
            juce::Component::SafePointer<SettingsView> safe (this);

            showColourOverrideDialog (&roleSwatch[r], current, true,
                                      [safe, r, light] (juce::Colour c, bool useTheme)
            {
                if (safe == nullptr)
                    return;

                if (useTheme)
                    Theme::resetRole (light, r);
                else
                    Theme::setRole (light, r, c);

                AppConfig::get().lightMode = Theme::isLight();
                applyTheme (Theme::isLight());

                if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
                    look->refreshColours();

                if (auto* top = safe->getTopLevelComponent())
                    restyleTree (*top);
                safe->refreshRoleRows();
                safe->repaint();
            });
        };
        addChildComponent (roleSwatch[r]);

        roleHex[r].setFont (uiFont (12.0f));
        roleHex[r].setInputRestrictions (7, "#0123456789abcdefABCDEF");
        roleHex[r].onReturnKey = [this, r] { commitRoleHex (r); };
        roleHex[r].onFocusLost = [this, r] { commitRoleHex (r); };
        addChildComponent (roleHex[r]);

        roleHex[r].onTextChange = [this, r]
        {
            juce::Colour c;
            const bool light = Theme::isLight();

            if (Theme::parseHex (roleHex[r].getText(), c))
            {
                Theme::setRole (light, r, c);

                if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
                {
                    // save writes the role table; applyTheme copies it into SCol
                    applyTheme (light);
                    look->refreshColours();
                }

                repaint();
                if (auto* top = getTopLevelComponent())
                    top->repaint();
            }
        };

        roleReset[r].setButtonText ("Reset");
        roleReset[r].onClick = [this, r]
        {
            const bool light = Theme::isLight();
            Theme::resetRole (light, r);
            AppConfig::get().lightMode = light;
            applyTheme (light);

            if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
                look->refreshColours();

            refreshRoleRows();
            repaint();
            if (auto* top = getTopLevelComponent())
                top->repaint();
        };
        addChildComponent (roleReset[r]);
    }

    resetAllRoles.onClick = [this]
    {
        Theme::resetAll (Theme::isLight());
        applyTheme (Theme::isLight());

        if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
            look->refreshColours();

        refreshRoleRows();
        repaint();
        if (auto* top = getTopLevelComponent())
            top->repaint();
    };
    addChildComponent (resetAllRoles);

    exportThemeButton.onClick = [this]
    {
        themeChooser = std::make_shared<juce::FileChooser> ("Export theme",
                                                            juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("surface.srftheme"),
                                                            "*.srftheme");
        juce::Component::SafePointer<SettingsView> safe (this);

        themeChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                   [safe] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;

            auto file = chooser.getResult();

            if (file.getFullPathName().isEmpty())
                return;

            if (file.getFileExtension().isEmpty())
                file = file.withFileExtension ("srftheme");

            juce::String error;

            if (! Theme::exportTheme (Theme::isLight(), file, error))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Export theme", error);
        });
    };
    addChildComponent (exportThemeButton);

    importThemeButton.onClick = [this]
    {
        themeChooser = std::make_shared<juce::FileChooser> ("Import theme",
                                                            juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                            "*.srftheme;*.txt");
        juce::Component::SafePointer<SettingsView> safe (this);

        themeChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                   [safe] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;

            const auto file = chooser.getResult();

            if (file.getFullPathName().isEmpty())
                return;

            juce::String error;

            if (! Theme::importTheme (Theme::isLight(), file, error))
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Import theme", error);
                return;
            }

            applyTheme (Theme::isLight());

            if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
                look->refreshColours();

            safe->refreshRoleRows();
            safe->repaint();
            if (auto* top = safe->getTopLevelComponent())
                top->repaint();
        });
    };
    addChildComponent (importThemeButton);

    rememberWindow.setVisible (false);
    addChildComponent (rememberWindow);
    zoomBox.setVisible (false);
    addChildComponent (zoomBox);
    densityBox.setVisible (false);
    addChildComponent (densityBox);

    // session --------------------------------------------------------------
    sessionInfo.setFont (uiFont (12.5f));
    sessionInfo.setColour (juce::Label::textColourId, SCol::muted);

    save.onClick = [this] { if (onSaveSession) onSaveSession (false); };
    saveAs.onClick = [this] { if (onSaveSession) onSaveSession (true); };
    load.onClick = [this] { if (onLoadSession) onLoadSession(); };
    fresh.onClick = [this] { if (onNewSession) onNewSession(); };

    for (auto* b : { &save, &saveAs, &load, &fresh })
        addChildComponent (*b);

    addChildComponent (sessionInfo);

    // shortcuts / about ----------------------------------------------------
    addChildComponent (shortcutsInfo);

    versionInfo.setFont (uiFont (12.5f));
    versionInfo.setColour (juce::Label::textColourId, SCol::muted);
    versionInfo.setJustificationType (juce::Justification::topLeft);
    addChildComponent (versionInfo);

    openDataFolder.onClick = [this]
    {
        engine.getAppDir().startAsProcess();
    };
    addChildComponent (openDataFolder);

    openLog.onClick = [this]
    {
        logFolder().createDirectory();
        logFolder().startAsProcess();
    };
    addChildComponent (openLog);

    resetData.onClick = [this] { resetAppData(); };
    addChildComponent (resetData);

    // connect phone ---------------------------------------------------------
    phoneRefresh.setColour (juce::TextButton::buttonColourId, SCol::primary.withAlpha (0.22f));
    phoneRefresh.setColour (juce::TextButton::textColourOffId, SCol::primary);
    phoneNextAddress.setColour (juce::TextButton::buttonColourId, SCol::surface);
    phoneNextAddress.setColour (juce::TextButton::textColourOffId, SCol::muted);
    phoneForget.setColour (juce::TextButton::buttonColourId, SCol::danger.withAlpha (0.18f));
    phoneForget.setColour (juce::TextButton::textColourOffId, SCol::danger);

    phoneRefresh.onClick = [this]
    {
        if (androidLink != nullptr)
            androidLink->refreshPairingCode();

        repaint();
    };
    addChildComponent (phoneRefresh);

    phoneNextAddress.onClick = [this]
    {
        const auto addresses = AndroidLink::allAddresses();
        phoneAddressIndex = addresses.isEmpty() ? 0 : (phoneAddressIndex + 1) % addresses.size();
        resized();
        repaint();
    };
    addChildComponent (phoneNextAddress);

    phoneForget.onClick = [this]
    {
        if (androidLink == nullptr)
            return;

        const auto result = juce::NativeMessageBox::showOkCancelBox (
            juce::MessageBoxIconType::WarningIcon, "Forget paired phones",
            "Remove every saved phone token? Phones will need to scan the QR code again.",
            this, nullptr);

        if (result)
        {
            androidLink->forgetPhones();
            repaint();
        }
    };
    addChildComponent (phoneForget);

    rebuildMidiInputs();
    rebuildPluginPaths();
    refreshRoleRows();
    showSection (audioSection);
    startTimerHz (2);
}

SettingsView::~SettingsView() = default;

void SettingsView::setSessionFile (const juce::File& file)
{
    sessionFile = file;
    refresh();
}

juce::Rectangle<int> SettingsView::contentArea() const
{
    return { 226, 96, 808, 620 };
}

void SettingsView::openSection (int index)
{
    showSection (juce::jlimit (0, numSections - 1, index));
}

void SettingsView::showSection (int index)
{
    section = juce::jlimit (0, numSections - 1, index);

    if (audio.isVisible() != (section == audioSection))
        audio.setVisible (section == audioSection);
    audioHint.setVisible (section == audioSection);

    for (auto* c : std::initializer_list<juce::Component*> {
             &midiChannel, &midiTranspose, &midiVelocity, &midiRefresh, &autoMidiInputs,
             &panicButton, &clearMidiMappings, &midiMonitor, &midiMapInfo,
             &pluginInfo, &scan, &clearPlugins, &scanAtLaunch, &pluginOnTop, &fitPluginWindows,
             &pluginPathBox, &addPluginPath, &removePluginPath,
             &lightModeToggle, &animationsToggle, &hoverHintsToggle,
             &resetAllRoles, &exportThemeButton, &importThemeButton,
             &save, &saveAs, &load, &fresh, &sessionInfo,
             &shortcutsInfo, &versionInfo, &openDataFolder, &openLog, &resetData })
        c->setVisible (section != routingSection
                       && section != audioSection && section != pluginsSection
                       && section != appearanceSection && section != sessionSection
                       && section != midiSection && section != shortcutsSection
                       && section != aboutSection && section != phoneSection);

    const bool midi = section == midiSection;
    for (auto* c : std::initializer_list<juce::Component*> { &midiChannel, &midiTranspose, &midiVelocity,
                                                             &midiRefresh, &autoMidiInputs,
                                                             &panicButton, &clearMidiMappings,
                                                             &midiMonitor, &midiMapInfo })
        c->setVisible (midi);

    for (auto* b : midiInputButtons)
        b->setVisible (midi);

    for (auto* b : midiOutputButtons)
        b->setVisible (midi);

    for (auto* c : std::initializer_list<juce::Component*> { &pluginInfo, &scan, &clearPlugins, &scanAtLaunch,
                                                             &pluginOnTop, &fitPluginWindows, &pluginPathBox,
                                                             &addPluginPath, &removePluginPath })
        c->setVisible (section == pluginsSection);

    const bool appearance = section == appearanceSection;

    for (auto* c : std::initializer_list<juce::Component*> { &lightModeToggle, &animationsToggle, &hoverHintsToggle,
                                                             &resetAllRoles, &exportThemeButton, &importThemeButton })
        c->setVisible (appearance);

    for (int r = 0; r < Theme::numRoles; ++r)
    {
        roleSwatch[r].setVisible (appearance);
        roleHex[r].setVisible (appearance);
        roleReset[r].setVisible (appearance);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &save, &saveAs, &load, &fresh, &sessionInfo })
        c->setVisible (section == sessionSection);

    for (auto* c : std::initializer_list<juce::Component*> { &shortcutsInfo })
        c->setVisible (section == shortcutsSection);

    for (auto* c : std::initializer_list<juce::Component*> { &versionInfo, &openDataFolder, &openLog, &resetData })
        c->setVisible (section == aboutSection);

    {
        const bool phone = section == phoneSection;
        const bool multipleAddresses = AndroidLink::allAddresses().size() > 1;
        phoneRefresh.setVisible (phone);
        phoneForget.setVisible (phone);
        phoneNextAddress.setVisible (phone && multipleAddresses);
    }

    if (routing != nullptr)
        routing->setVisible (section == routingSection);

    refresh();
    resized();
    repaint();
}

void SettingsView::rebuildRoleRows()
{
    refreshRoleRows();
}

void SettingsView::refreshRoleRows()
{
    const bool light = Theme::isLight();

    for (int r = 0; r < Theme::numRoles; ++r)
    {
        roleSwatch[r].setColour (juce::TextButton::buttonColourId, Theme::colourFor (light, r));
        roleSwatch[r].setButtonText ({});
        roleHex[r].setText (Theme::toHex (Theme::colourFor (light, r)), false);
    }

    lightModeToggle.setToggleState (light, juce::dontSendNotification);
    animationsToggle.setToggleState (AppConfig::get().animationsOn, juce::dontSendNotification);
    hoverHintsToggle.setToggleState (AppConfig::get().showHoverHints, juce::dontSendNotification);
}

void SettingsView::commitRoleHex (int role)
{
    juce::Colour colour;
    const bool light = Theme::isLight();
    if (! juce::isPositiveAndBelow (role, Theme::numRoles)
        || ! Theme::parseHex (roleHex[role].getText(), colour))
        return;

    Theme::setRole (light, role, colour);
    AppConfig::get().lightMode = light;
    applyTheme (light);

    if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        look->refreshColours();

    if (auto* top = getTopLevelComponent())
        restyleTree (*top);
    refreshRoleRows();
    repaint();

    if (onThemeChanged)
        onThemeChanged();
}

void SettingsView::resetAppData()
{
    if (! juce::NativeMessageBox::showOkCancelBox (
            juce::MessageBoxIconType::WarningIcon,
            "Reset all app data",
            "This removes Surface preferences, layouts, local sessions, plugin scan data, themes and custom metronome styles. A complete backup is created first. Session files saved elsewhere are not touched. Surface will close so the reset can take effect.",
            this, nullptr))
        return;

    const auto dataFolder = engine.getAppDir();
    const auto backupFolder = dataFolder.getSiblingFile (
        "Surface-backup-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S")
        + "-" + juce::String (juce::Random::getSystemRandom().nextInt (1000000)));

    if (! dataFolder.copyDirectoryTo (backupFolder))
    {
        juce::NativeMessageBox::showMessageBoxAsync (
            juce::MessageBoxIconType::WarningIcon, "Reset cancelled",
            "Surface could not create the backup. No app data was removed.", this);
        return;
    }

    const auto children = dataFolder.findChildFiles (juce::File::findFilesAndDirectories, false);
    for (const auto& child : children)
    {
        if (! child.deleteRecursively())
        {
            juce::NativeMessageBox::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon, "Reset incomplete",
                "Surface could not remove " + child.getFullPathName()
                    + ". Your complete backup is at:\n" + backupFolder.getFullPathName(),
                this);
            return;
        }
    }

    AppConfig::get() = AppConfig {};
    AppConfig::get().save();
    Theme::resetAll (false);
    Theme::resetAll (true);

    juce::NativeMessageBox::showMessageBoxAsync (
        juce::MessageBoxIconType::InfoIcon, "App data reset",
        "Surface's local data has been reset. Backup: " + backupFolder.getFullPathName(),
        this);

    if (onResetData)
        onResetData();
}

void SettingsView::applyAppearance()
{
    const bool light = AppConfig::get().lightMode;
    applyTheme (light);
    SCol::uiScale = 1.0f;

    for (int i = 0; i < numAccentPresets; ++i)
        SCol::accent = SCol::accent;

    if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
    {
        look->refreshColours();
        juce::LookAndFeel::setDefaultLookAndFeel (look);
    }

    if (auto* top = getTopLevelComponent())
        restyleTree (*top);

    refreshRoleRows();
    repaint();

    if (onThemeChanged)
        onThemeChanged();
}

void SettingsView::rebuildMidiInputs()
{
    midiInputButtons.clear();
    midiInputIds.clear();

    auto& devices = engine.deviceManager();

    for (const auto& input : juce::MidiInput::getAvailableDevices())
    {
        auto* button = midiInputButtons.add (new juce::ToggleButton (input.name));
        midiInputIds.add (input.identifier);
        button->setToggleState (devices.isMidiInputDeviceEnabled (input.identifier), juce::dontSendNotification);
        button->setClickingTogglesState (true);

        const auto identifier = input.identifier;
        button->onClick = [this, identifier, button]
        {
            engine.deviceManager().setMidiInputDeviceEnabled (identifier, button->getToggleState());
        };

        addChildComponent (button, false);
        button->setVisible (section == midiSection);
    }


    midiOutputButtons.clear();
    midiOutputIds.clear();

    for (const auto& out : juce::MidiOutput::getAvailableDevices())
    {
        auto* button = midiOutputButtons.add (new juce::ToggleButton (out.name));
        midiOutputIds.add (out.identifier);
        button->setColour (juce::ToggleButton::textColourId, SCol::text);
        button->setColour (juce::ToggleButton::tickColourId, SCol::primary);
        button->setToggleState (engine.isMidiOutputDeviceActive (out.identifier), juce::dontSendNotification);
        button->setClickingTogglesState (true);

        const auto identifier = out.identifier;
        button->onClick = [this, identifier, button]
        {
            engine.toggleMidiOutputDevice (identifier);
            button->setToggleState (engine.isMidiOutputDeviceActive (identifier), juce::dontSendNotification);
            resized();
        };

        addChildComponent (button, false);
        button->setVisible (section == midiSection);
    }

    midiChannel.setSelectedId (engine.getMidiChannelFilter() + 1, juce::dontSendNotification);
    midiTranspose.setSelectedId (engine.getMidiTranspose() + 25, juce::dontSendNotification);
    midiVelocity.setSelectedId (engine.getVelocityCurve() + 1, juce::dontSendNotification);
    autoMidiInputs.setToggleState (AppConfig::get().autoEnableMidiInputs, juce::dontSendNotification);
    resized();
}

void SettingsView::rebuildPluginPaths()
{
    pluginPathBox.clear (juce::dontSendNotification);

    const auto& paths = engine.getExtraPluginPaths();

    for (int i = 0; i < paths.size(); ++i)
        pluginPathBox.addItem (paths[i].getFullPathName(), i + 1);

    if (paths.isEmpty())
        pluginPathBox.setTextWhenNothingSelected ("No extra folders");
}

void SettingsView::refresh()
{
    phoneRefresh.setColour (juce::TextButton::buttonColourId, SCol::primary.withAlpha (0.20f));
    phoneRefresh.setColour (juce::TextButton::textColourOffId, SCol::primary);
    phoneNextAddress.setColour (juce::TextButton::buttonColourId, SCol::surface);
    phoneNextAddress.setColour (juce::TextButton::textColourOffId, SCol::text);
    phoneForget.setColour (juce::TextButton::buttonColourId, SCol::danger.withAlpha (0.16f));
    phoneForget.setColour (juce::TextButton::textColourOffId, SCol::danger);

    if (section == audioSection)
    {
        if (auto* device = engine.deviceManager().getCurrentAudioDevice())
            audioHint.setText ("Audio ready  " + kDot + "  " + device->getName()
                                   + "  " + kDot + "  "
                                   + juce::String (device->getCurrentSampleRate(), 0) + " Hz",
                               juce::dontSendNotification);
        else
            audioHint.setText ("No active audio device. Select one below to enable playback.",
                               juce::dontSendNotification);

        audioHint.setVisible (true);
    }

    const bool scanning = engine.isScanning();
    pluginInfo.setText (juce::String (engine.getKnownPluginCount()) + " plugins scanned"
                            + (scanning ? "  " + kDot + "  scanning..." : ""),
                        juce::dontSendNotification);

    scan.setEnabled (! scanning);
    scanAtLaunch.setToggleState (AppConfig::get().scanAtStartup, juce::dontSendNotification);
    pluginOnTop.setToggleState (AppConfig::get().pluginWindowsOnTop, juce::dontSendNotification);
    fitPluginWindows.setToggleState (AppConfig::get().fitPluginWindows, juce::dontSendNotification);

    sessionInfo.setText (sessionFile.existsAsFile()
                             ? "Current session: " + sessionFile.getFullPathName()
                             : juce::String ("No session file yet. Save writes a .srf file."),
                         juce::dontSendNotification);

    versionInfo.setText ("Surface  " + appVersionString() + "\n"
                             + "Data folder:  " + engine.getAppDir().getFullPathName() + "\n"
                             + "Crash logs:  " + logFolder().getFullPathName()
                             + "  (last 10 kept, never uploaded)",
                         juce::dontSendNotification);

    if (section == midiSection)
    {
        juce::String monitorText;
        const auto& lines = engine.getMidiMonitor();

        for (int i = juce::jmax (0, (int) lines.size() - 10); i < (int) lines.size(); ++i)
            monitorText << lines[(size_t) i] << "\n";

        midiMonitor.setText (monitorText.isNotEmpty() ? monitorText : "No MIDI activity yet.",
                             juce::dontSendNotification);
        midiMapInfo.setText ("CC mappings:\n" + engine.describeCcMappings(), juce::dontSendNotification);

        midiChannel.setSelectedId (engine.getMidiChannelFilter() + 1, juce::dontSendNotification);
        midiTranspose.setSelectedId (engine.getMidiTranspose() + 25, juce::dontSendNotification);
        midiVelocity.setSelectedId (engine.getVelocityCurve() + 1, juce::dontSendNotification);
        autoMidiInputs.setToggleState (AppConfig::get().autoEnableMidiInputs, juce::dontSendNotification);

        auto& devices = engine.deviceManager();

        for (int i = 0; i < midiInputButtons.size() && i < midiInputIds.size(); ++i)
            midiInputButtons[i]->setToggleState (devices.isMidiInputDeviceEnabled (midiInputIds[i]),
                                                  juce::dontSendNotification);

        for (int i = 0; i < midiOutputButtons.size() && i < midiOutputIds.size(); ++i)
            midiOutputButtons[i]->setToggleState (engine.isMidiOutputDeviceActive (midiOutputIds[i]),
                                                  juce::dontSendNotification);
    }

    if (section == pluginsSection && pluginPathBox.getNumItems() == 0)
        rebuildPluginPaths();
}

void SettingsView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    // sub-navigation card
    const juce::Rectangle<float> navCard (16.0f, 16.0f, 190.0f, (float) juce::jmax (240, getHeight() - 32));
    drawSoftShadow (g, navCard, 10.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (navCard, 10.0f);

    for (int i = 0; i < numSections; ++i)
    {
        const juce::Rectangle<int> r (26, 30 + i * 40, 170, 34);
        const bool sel = (i == section);

        if (sel)
        {
            g.setColour (SCol::primary.withAlpha (0.16f));
            g.fillRoundedRectangle (r.toFloat(), 10.0f);
        }

        g.setColour (sel ? SCol::primary : SCol::text);
        g.setFont (uiFont (13.0f, sel));
        g.drawText (settingsSectionTitle (i), r.getX() + 14, r.getY(), r.getWidth() - 20, r.getHeight(),
                    juce::Justification::centredLeft);
    }

    g.setColour (SCol::text);
    g.setFont (uiFont (18.0f, true));
    g.drawText (settingsSectionTitle (section), 226, 24, 500, 26, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (settingsSectionBlurb (section), 226, 54, 760, 18, juce::Justification::centredLeft);

    // content card
    if (section != routingSection)
    {
        const juce::Rectangle<float> card (226.0f, 96.0f, (float) juce::jmax (600, getWidth() - 266), (float) juce::jmax (360, getHeight() - 112));
        g.setColour (SCol::background.withAlpha (0.18f));
        g.fillRoundedRectangle (card.translated (0.0f, 3.0f).expanded (2.0f), 12.0f);
        g.setColour (SCol::panel);
        g.fillRoundedRectangle (card, 10.0f);
    }

    if (section == appearanceSection)
    {
        g.setFont (uiFont (12.5f));

        for (int r = 0; r < Theme::numRoles; ++r)
        {
            const int y = 146 + r * 30;
            g.setColour (SCol::text);
            g.setFont (uiFont (12.5f));
            g.drawText (Theme::roleName (r), 294, y, 110, 24, juce::Justification::centredLeft);
        }
    }

    if (section == midiSection)
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("Inputs", 250, 110, 200, 18, juce::Justification::centredLeft);
        g.drawText ("Channel filter", 668, 112, 140, 18, juce::Justification::centredLeft);
        g.drawText ("Transpose", 668, 160, 140, 18, juce::Justification::centredLeft);
        g.drawText ("Velocity curve", 668, 208, 140, 18, juce::Justification::centredLeft);
        g.drawText ("MIDI output", 668, 256, 140, 18, juce::Justification::centredLeft);
    }

    if (section == audioSection)
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("Driver type, device, sample rate, buffer size and channels. Use the ASIO control panel for the driver's own settings.",
                    250, 668, 760, 18, juce::Justification::centredLeft, true);
    }

    if (section == phoneSection)
        paintPhonePanel (g);
}

void SettingsView::paintPhonePanel (juce::Graphics& g)
{
    if (androidLink == nullptr)
        return;

    auto addresses = AndroidLink::allAddresses();

    if (addresses.isEmpty())
        addresses.add ("127.0.0.1");

    phoneAddressIndex = juce::jlimit (0, addresses.size() - 1, phoneAddressIndex);
    const auto host = addresses[phoneAddressIndex];
    const auto code = androidLink->getPairingCode();
    const int secondsLeft = androidLink->getPairingSecondsLeft();
    const auto payload = androidLink->buildQrPayload (host);
    const bool connected = androidLink->hasClient();

    // QR card (never contains a token, only the short-lived pairing code)
    const juce::Rectangle<int> qrArea (250, 122, 252, 252);
    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (qrArea.toFloat(), 16.0f);

    try
    {
        const auto qr = qrcodegen::QrCode::encodeText (payload.toRawUTF8(), qrcodegen::QrCode::Ecc::MEDIUM);
        const int n = qr.getSize();
        const int modules = n + 8;                 // 4-module quiet zone on each side
        const float cell = 218.0f / (float) modules;
        const float x0 = (float) qrArea.getX() + ((float) qrArea.getWidth() - cell * (float) modules) * 0.5f;
        const float y0 = (float) qrArea.getY() + ((float) qrArea.getHeight() - cell * (float) modules) * 0.5f;

        g.setColour (juce::Colours::black);

        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                if (qr.getModule (x, y))
                    g.fillRect (x0 + (float) (x + 4) * cell, y0 + (float) (y + 4) * cell,
                                cell + 0.35f, cell + 0.35f);
    }
    catch (...)
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("QR could not be generated", qrArea, juce::Justification::centred);
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawFittedText ("Scan this QR in MIDI Surface, or enter the address, port and short-lived code under Enter IP & code manually.",
                      250, 384, 264, 34, juce::Justification::centredTop, 2);

    const int x = 540;
    const int right = juce::jmax (900, getWidth() - 36);
    const int textW = juce::jmax (280, right - x);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("In MIDI Surface choose Use Surface desktop. Use the same Wi-Fi, or a USB tethering cable connection.",
                      x, 112, textW, 40, juce::Justification::topLeft, 3);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawText ("Desktop address", x, 154, 260, 16, juce::Justification::centredLeft);

    g.setColour (SCol::text);
    g.setFont (uiFont (21.0f, true));
    g.drawText (host, x, 168, 270, 30, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.5f));
    g.drawText ("Port " + juce::String (AndroidLink::port) + "  " + kDot + "  Protocol v1  " + kDot + "  TCP / IPv4 LAN",
                x, 204, 480, 18, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawText ("Short-lived pairing code", x, 236, 260, 16, juce::Justification::centredLeft);

    g.setColour (SCol::accent);
    g.setFont (uiFont (34.0f, true));
    const auto spaced = code.length() >= 6 ? code.substring (0, 3) + " " + code.substring (3, 6) : code;
    g.drawText (spaced, x, 250, 220, 46, juce::Justification::centredLeft);

    const int mins = secondsLeft / 60;
    const int secs = secondsLeft % 60;
    const auto countdown = "expires in " + juce::String (mins) + ":" + juce::String (secs).paddedLeft ('0', 2);
    g.setColour (secondsLeft <= 15 ? SCol::danger : SCol::muted);
    g.setFont (uiFont (12.5f, secondsLeft <= 15));
    g.drawText (countdown, x + 220, 264, 180, 20, juce::Justification::centredLeft);

    // phone status
    g.setColour (connected ? SCol::success : SCol::muted);
    g.fillEllipse ((float) x, 316.0f, 9.0f, 9.0f);
    g.setColour (connected ? SCol::success : SCol::muted);
    g.setFont (uiFont (13.0f, connected));
    const auto status = connected
        ? (androidLink->clientUsesLinkValues() ? "Phone connected - layout and values live over Wi-Fi"
                                                 : "Phone connected")
        : "Waiting for a phone";
    g.drawText (status, x + 16, 308, textW - 16, 24, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.5f));
    const int tokens = androidLink->getTokenCount();
    juce::String second = tokens > 0 ? (juce::String (tokens) + (tokens == 1 ? " phone token stored" : " phone tokens stored"))
                                     : juce::String ("No phones paired yet");
    if (addresses.size() > 1)
        second << "  " << kDot << "  " << juce::String (phoneAddressIndex + 1) + " of " + juce::String (addresses.size()) + " addresses";
    g.drawText (second, x, 332, textW, 18, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("The code rotates every 2 minutes; the QR contains only this short-lived code and never a stored token. USB cable: turn on USB tethering on the phone, then use Next address if the USB network address is not shown. If the phone cannot connect, allow Surface through Windows Firewall on Private networks (TCP 47832 and UDP 47833) and avoid guest or AP-isolated Wi-Fi.",
                      x, 388, juce::jmax (320, right - x), 70, juce::Justification::topLeft, 5);
}

void SettingsView::resized()
{
    // audio
    audio.setBounds (244, 108, juce::jmax (500, getWidth() - 300), juce::jlimit (220, 540, getHeight() - 150));

    // midi
    int y = 132;

    for (int i = 0; i < midiInputButtons.size(); ++i)
    {
        midiInputButtons[i]->setBounds (250, y, 370, 24);
        y += 26;
    }

    const int listBottom = juce::jmax (108, y);
    midiRefresh.setBounds (250, listBottom + 6, 84, 24);
    autoMidiInputs.setBounds (342, listBottom + 6, 280, 24);

    midiChannel.setBounds (668, 132, 160, 26);
    midiTranspose.setBounds (668, 180, 160, 26);
    midiVelocity.setBounds (668, 228, 160, 26);

    const int outputRows = juce::jmax (1, midiOutputButtons.size());
    for (int i = 0; i < midiOutputButtons.size(); ++i)
        midiOutputButtons[i]->setBounds (668, 278 + i * 24, 240, 22);

    const int midiControlsY = 278 + outputRows * 24 + 6;
    panicButton.setBounds (668, midiControlsY, 84, 28);
    clearMidiMappings.setBounds (760, midiControlsY, 130, 28);
    midiMonitor.setBounds (668, midiControlsY + 44, 340, juce::jmax (80, 600 - (midiControlsY + 44)));

    const int mapTop = juce::jmax (listBottom + 44, 380);
    midiMapInfo.setBounds (250, mapTop, 400, juce::jmax (40, 700 - mapTop));

    // plugins
    pluginInfo.setBounds (250, 112, 600, 20);
    scan.setBounds (250, 142, 118, 28);
    clearPlugins.setBounds (378, 142, 96, 28);
    scanAtLaunch.setBounds (250, 186, 340, 24);
    pluginPathBox.setBounds (250, 236, 360, 28);
    addPluginPath.setBounds (620, 236, 110, 28);
    removePluginPath.setBounds (738, 236, 84, 28);
    pluginOnTop.setBounds (250, 284, 340, 24);
    fitPluginWindows.setBounds (250, 316, 360, 24);

    // appearance
    lightModeToggle.setBounds (250, 110, 260, 24);

    for (int r = 0; r < Theme::numRoles; ++r)
    {
        const int rowY = 146 + r * 30;
        roleSwatch[r].setBounds (250, rowY, 32, 24);
        roleHex[r].setBounds (410, rowY, 110, 24);
        roleReset[r].setBounds (530, rowY, 66, 24);
    }

    resetAllRoles.setBounds (250, 486, 100, 28);
    exportThemeButton.setBounds (360, 486, 120, 28);
    importThemeButton.setBounds (490, 486, 120, 28);
    animationsToggle.setBounds (250, 526, 340, 24);
    hoverHintsToggle.setBounds (250, 560, 440, 24);

    // session
    sessionInfo.setBounds (250, 112, 740, 22);
    save.setBounds (250, 150, 84, 30);
    saveAs.setBounds (342, 150, 104, 30);
    load.setBounds (454, 150, 84, 30);
    fresh.setBounds (546, 150, 120, 30);

    // routing
    if (routing != nullptr)
        routing->setBounds (226, 96, juce::jmax (400, getWidth() - 256), juce::jmax (200, getHeight() - 112));

    // shortcuts / about
    shortcutsInfo.setBounds (250, 116, 740, 480);
    versionInfo.setBounds (250, 112, 740, 110);
    audioHint.setBounds (250, 78, juce::jmax (400, getWidth() - 300), 22);
    openDataFolder.setBounds (250, 240, 140, 30);
    openLog.setBounds (400, 240, 130, 30);
    resetData.setBounds (550, 240, 160, 30);

    // connect phone
    phoneRefresh.setBounds (540, 358, 118, 28);
    phoneForget.setBounds (666, 358, 180, 28);
    phoneNextAddress.setBounds (760, 168, 138, 28);
}

void SettingsView::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < numSections; ++i)
    {
        if (juce::Rectangle<int> (26, 30 + i * 40, 170, 34).contains (e.getPosition()))
        {
            showSection (i);
            return;
        }
    }
}

void SettingsView::mouseMove (const juce::MouseEvent& e)
{
    for (int i = 0; i < numSections; ++i)
    {
        if (juce::Rectangle<int> (26, 30 + i * 40, 170, 34).contains (e.getPosition()))
        {
            setTooltip (settingsSectionBlurb (i));
            return;
        }
    }

    setTooltip ({});
}

void SettingsView::mouseExit (const juce::MouseEvent&)
{
    setTooltip ({});
}

void SettingsView::timerCallback()
{
    if (! isVisible())
        return;

    if (section == midiSection || section == audioSection)
        refresh();

    if (section == phoneSection)
        repaint();
}
//==============================================================================
MetronomeView::MetronomeView (Engine& e)
    : engine (e)
{
    setOpaque (false);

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

    // tap tempo, count-in and MIDI clock
    tapTempo.onClick = [this]
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();

        if (! tapTimes.isEmpty() && now - (double) tapTimes[tapTimes.size() - 1] > 2000.0)
            tapTimes.clear();

        tapTimes.add ((juce::int64) now);

        while (tapTimes.size() > 8)
            tapTimes.remove (0);

        if (tapTimes.size() >= 2)
        {
            const double interval = (double) (tapTimes[tapTimes.size() - 1] - tapTimes[0])
                                    / (double) (tapTimes.size() - 1);

            if (interval > 50.0 && interval < 2000.0)
            {
                engine.setBpm (60000.0 / interval);
                bpm.setValue (engine.getBpm(), juce::dontSendNotification);
            }
        }
    };
    addAndMakeVisible (tapTempo);
    tapTempo.setTooltip ("Tap several times to set the tempo.");
    clickVolume.setTooltip ("Set the volume of the main metronome click.");
    patternVolume.setTooltip ("Set the volume of the optional rhythm pattern.");
    followClock.setTooltip ("Use incoming MIDI clock to follow an external tempo.");
    sendClock.setTooltip ("Send Surface's MIDI clock to the selected MIDI output.");

    countInBox.addItem ("Off", 1);
    countInBox.addItem ("1 bar", 2);
    countInBox.addItem ("2 bars", 3);
    countInBox.onChange = [this]
    {
        const int bars = juce::jmax (0, countInBox.getSelectedId() - 1);
        engine.setCountInBars (bars);
        AppConfig::get().countInBars = bars;
        AppConfig::get().save();
    };
    addAndMakeVisible (countInBox);

    followClock.setClickingTogglesState (true);
    followClock.onClick = [this]
    {
        engine.setFollowExternalClock (followClock.getToggleState());
        AppConfig::get().followClock = followClock.getToggleState();
        AppConfig::get().save();
    };
    addAndMakeVisible (followClock);

    sendClock.setClickingTogglesState (true);
    sendClock.onClick = [this]
    {
        engine.setSendMidiClock (sendClock.getToggleState());
        AppConfig::get().sendClock = sendClock.getToggleState();
        AppConfig::get().save();
    };
    addAndMakeVisible (sendClock);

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
    countInBox.setSelectedId (engine.getCountInBars() + 1, juce::dontSendNotification);
    followClock.setToggleState (engine.isFollowingExternalClock(), juce::dontSendNotification);
    sendClock.setToggleState (engine.isSendingMidiClock(), juce::dontSendNotification);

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
    if (! compactMode)
    {
        drawSoftShadow (g, getLocalBounds().toFloat(), 12.0f);
        g.setColour (SCol::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (compactMode ? 11.0f : 12.0f));

    if (verticalMode)
    {
        const int width = getWidth();
        g.setColour (SCol::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("Metronome", 12, 8, width - 24, 22, juce::Justification::centredLeft);
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText ("Style", 12, 36, width - 24, 18, juce::Justification::centredLeft);
        g.drawText ("Spacing", 12, 178, width - 24, 18, juce::Justification::centredLeft);
        g.drawText ("Tempo", 12, 232, width - 24, 18, juce::Justification::centredLeft);
        g.drawText ("Click volume", 12, 292, width - 24, 18, juce::Justification::centredLeft);
        g.drawText ("Pattern volume", 12, 350, width - 24, 18, juce::Justification::centredLeft);
        g.drawText ("Count-in", 12, 408, width - 24, 18, juce::Justification::centredLeft);
        return;
    }

    if (compactMode)
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (13.0f, true));
        g.drawText ("Metronome", 8, 2, 100, 20, juce::Justification::centredLeft);
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawText ("Tempo", 8, 68, 64, 22, juce::Justification::centredLeft);
        const int rightColumn = getWidth() / 2 + 8;
        g.drawText ("Click volume", 8, 98, rightColumn - 20, 20, juce::Justification::centredLeft);
        g.drawText ("Pattern volume", rightColumn, 98, getWidth() - rightColumn - 8, 20,
                    juce::Justification::centredLeft);
        g.drawText ("Count-in", 8, 136, 76, 22, juce::Justification::centredLeft);
        return;
    }

    g.drawText ("Style", 8, 12, 100, 18, juce::Justification::centredLeft);
    g.drawText ("Tempo", 8, 96, 100, 18, juce::Justification::centredLeft);
    g.drawText ("Click volume", 8, 138, 110, 18, juce::Justification::centredLeft);
    g.drawText ("Pattern volume", 8, 178, 110, 18, juce::Justification::centredLeft);
    g.drawText ("Count-in", 8, 220, 100, 18, juce::Justification::centredLeft);
}

void MetronomeView::resized()
{
    if (verticalMode)
    {
        const int width = getWidth();
        const int innerWidth = juce::jmax (120, width - 24);
        styleBox.setBounds (12, 54, innerWidth, 28);
        addStyle.setBounds (12, 88, (innerWidth - 8) / 2, 26);
        deleteStyle.setBounds (20 + (innerWidth - 8) / 2, 88, (innerWidth - 8) / 2, 26);
        clickOn.setBounds (12, 120, innerWidth, 24);
        patternOn.setBounds (12, 148, innerWidth, 24);
        spacing.setBounds (12, 198, innerWidth, 28);
        bpm.setBounds (12, 252, innerWidth - 88, 30);
        tapTempo.setBounds (width - 88, 252, 76, 30);
        clickVolume.setBounds (12, 312, innerWidth, 28);
        patternVolume.setBounds (12, 370, innerWidth, 28);
        countInBox.setBounds (12, 428, innerWidth, 28);
        followClock.setBounds (12, 464, innerWidth, 24);
        sendClock.setBounds (12, 494, innerWidth, 24);
        return;
    }

    if (compactMode)
    {
        const int width = getWidth();
        styleBox.setBounds (108, 0, juce::jmax (120, width - 350), 26);
        addStyle.setBounds (width - 228, 0, 100, 26);
        deleteStyle.setBounds (width - 120, 0, 112, 26);
        clickOn.setBounds (8, 32, 112, 26);
        patternOn.setBounds (128, 32, 154, 26);
        spacing.setBounds (290, 32, juce::jmax (120, width - 298), 26);
        bpm.setBounds (76, 66, juce::jmax (150, width - 180), 26);
        tapTempo.setBounds (width - 92, 66, 84, 26);
        const int gap = 18;
        const int columnWidth = juce::jmax (190, (width - 16 - gap) / 2);
        const int rightColumn = 8 + columnWidth + gap;
        clickVolume.setBounds (8, 118, columnWidth, 26);
        patternVolume.setBounds (rightColumn, 118, juce::jmax (190, width - rightColumn - 8), 26);
        countInBox.setBounds (84, 156, 124, 26);
        followClock.setBounds (220, 156, 196, 26);
        sendClock.setBounds (426, 156, juce::jmax (120, width - 434), 26);
        return;
    }

    styleBox.setBounds (110, 6, 230, 28);
    addStyle.setBounds (350, 6, 110, 28);
    deleteStyle.setBounds (468, 6, 84, 28);

    clickOn.setBounds (110, 50, 130, 24);
    patternOn.setBounds (260, 50, 190, 24);
    spacing.setBounds (470, 48, 150, 28);

    bpm.setBounds (110, 88, 420, 30);
    tapTempo.setBounds (540, 88, 76, 30);

    clickVolume.setBounds (110, 130, 420, 30);
    patternVolume.setBounds (110, 170, 420, 30);

    countInBox.setBounds (110, 214, 130, 28);
    followClock.setBounds (110, 254, 340, 24);
    sendClock.setBounds (110, 288, 280, 24);
}
void MetronomeView::setCompactMode (bool shouldBeCompact)
{
    compactMode = shouldBeCompact;
    resized();
    repaint();
}

void MetronomeView::setVerticalMode (bool shouldBeVertical)
{
    verticalMode = shouldBeVertical;
    resized();
    repaint();
}
//==============================================================================
class PopupHost : public juce::Component
{
public:
    PopupHost()
    {
        setWantsKeyboardFocus (true);
    }

    void setContent (std::unique_ptr<juce::Component> newContent)
    {
        content = std::move (newContent);

        if (content != nullptr)
        {
            addAndMakeVisible (*content);
            resized();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.52f));

        if (content != nullptr)
        {
            const auto area = content->getBounds().toFloat().expanded (1.0f);
            g.setColour (SCol::primary.withAlpha (0.24f));
            g.drawRoundedRectangle (area, 12.0f, 1.0f);
        }
    }

    void resized() override
    {
        if (content == nullptr)
            return;

        const int w = content->getWidth();
        const int h = content->getHeight();
        const int x = juce::jmax (0, (getWidth() - w) / 2);
        const int y = juce::jmax (0, (getHeight() - h) / 2);
        content->setBounds (x, y, w, h);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (content != nullptr && ! content->getBounds().contains (e.getPosition()))
            if (onOutsideClick)
                onOutsideClick();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (onOutsideClick)
                onOutsideClick();
            return true;
        }

        return false;
    }

    std::function<void()> onOutsideClick;

private:
    std::unique_ptr<juce::Component> content;
};

static void stylePopupButton (juce::TextButton& button, juce::Colour bg, juce::Colour fg)
{
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
}

//==============================================================================
class MidiInputSettingsPanel : public juce::Component,
                               private juce::Timer
{
public:
    MidiInputSettingsPanel (Engine& e, juce::String id, juce::String name)
        : engine (e), deviceId (std::move (id)), deviceName (std::move (name))
    {
        setOpaque (true);
        setSize (580, 552);

        for (int v = -24; v <= 24; ++v)
            transposeBox.addItem ((v > 0 ? "+" : "") + juce::String (v), v + 25);
        transposeBox.onChange = [this] { apply(); };
        styleCombo (transposeBox);
        addAndMakeVisible (transposeBox);

        octDown.onClick = [this] { nudgeTranspose (-12); };
        octUp.onClick = [this] { nudgeTranspose (12); };
        for (auto* b : { &octDown, &octUp })
        {
            b->setColour (juce::TextButton::buttonColourId, SCol::surface);
            b->setColour (juce::TextButton::textColourOffId, SCol::text);
            addAndMakeVisible (*b);
        }

        channelBox.addItem ("All channels", 1);
        for (int c = 1; c <= 16; ++c)
            channelBox.addItem ("Channel " + juce::String (c), c + 1);
        channelBox.onChange = [this] { apply(); };
        styleCombo (channelBox);
        addAndMakeVisible (channelBox);

        const char* names[] { "Block notes", "Block CC", "Block pitch bend",
                              "Block program change", "Block clock", "Block SysEx" };
        juce::ToggleButton* toggles[] { &blockNotesBtn, &blockCcBtn, &blockPitchBtn,
                                        &blockProgramBtn, &blockClockBtn, &blockSysexBtn };
        for (int i = 0; i < 6; ++i)
        {
            toggles[i]->setButtonText (names[i]);
            toggles[i]->setColour (juce::ToggleButton::textColourId, SCol::text);
            toggles[i]->setColour (juce::ToggleButton::tickColourId, SCol::primary);
            toggles[i]->onClick = [this] { apply(); };
            addAndMakeVisible (*toggles[i]);
        }

        panicButton.setColour (juce::TextButton::buttonColourId, SCol::danger.withAlpha (0.18f));
        panicButton.setColour (juce::TextButton::textColourOffId, SCol::danger);
        panicButton.onClick = [this] { engine.panicMidiInput (deviceId); };
        addAndMakeVisible (panicButton);

        resetButton.setColour (juce::TextButton::buttonColourId, SCol::surface);
        resetButton.setColour (juce::TextButton::textColourOffId, SCol::text);
        resetButton.onClick = [this]
        {
            loadSettings (Engine::MidiInputSettings());
            apply();
        };
        addAndMakeVisible (resetButton);

        stylePopupButton (closeButton, SCol::surface, SCol::text);
        closeButton.onClick = [this]
        {
            if (onClose)
                onClose();
        };
        addAndMakeVisible (closeButton);

        loadSettings (engine.getMidiInputSettings (deviceId));
        startTimerHz (20);
    }

    std::function<void()> onClose;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (SCol::panel);

        g.setColour (SCol::text);
        g.setFont (uiFont (16.0f, true));
        g.drawText ("MIDI input settings", 20, 12, 440, 24, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText (deviceName, 20, 36, 450, 18, juce::Justification::centredLeft, true);

        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("TRANSPOSE THIS INPUT", 20, 64, 260, 16, juce::Justification::centredLeft);
        g.drawText ("LISTEN ON", 20, 128, 220, 16, juce::Justification::centredLeft);
        g.drawText ("IGNORE FROM THIS INPUT", 320, 64, 240, 16, juce::Justification::centredLeft);

        // live notes
        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("LIVE NOTES FROM THIS INPUT", 20, 252, 300, 16, juce::Justification::centredLeft);

        const double now = juce::Time::getMillisecondCounterHiRes();
        const bool active = (now - engine.getMidiInputLastActivityMs (deviceId)) < 350.0;
        g.setColour (active ? SCol::success : SCol::secondary);
        g.fillEllipse (548.0f, 254.0f, 9.0f, 9.0f);

        g.setColour (SCol::surface.withAlpha (0.55f));
        g.fillRoundedRectangle (20.0f, 270.0f, 540.0f, 196.0f, 8.0f);

        paintPiano (g, juce::Rectangle<float> (38.0f, 292.0f, 504.0f, 68.0f));

        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f));
        const auto last = engine.getMidiInputLastText (deviceId);
        g.drawFittedText (last.isNotEmpty() ? last : "Play notes or move controls on this input to see them here.",
                          38, 382, 504, 36, juce::Justification::centredLeft, 2);

        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f));
        g.drawFittedText ("Transpose and blocking apply only to this MIDI input. Settings are saved automatically. Click outside to close.",
                          20, 474, 540, 20, juce::Justification::centredLeft, 1);
    }

    void resized() override
    {
        transposeBox.setBounds (20, 84, 92, 28);
        octDown.setBounds (120, 84, 78, 28);
        octUp.setBounds (206, 84, 82, 28);
        channelBox.setBounds (20, 148, 190, 28);

        juce::ToggleButton* toggles[] { &blockNotesBtn, &blockCcBtn, &blockPitchBtn,
                                        &blockProgramBtn, &blockClockBtn, &blockSysexBtn };
        for (int i = 0; i < 6; ++i)
            toggles[i]->setBounds (320, 88 + i * 25, 240, 22);

        closeButton.setBounds (500, 12, 60, 26);
        panicButton.setBounds (20, 506, 150, 28);
        resetButton.setBounds (180, 506, 140, 28);
    }

private:
    static void styleCombo (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, SCol::surface);
        box.setColour (juce::ComboBox::textColourId, SCol::text);
        box.setColour (juce::ComboBox::outlineColourId, SCol::border);
        box.setColour (juce::ComboBox::arrowColourId, SCol::muted);
    }

    static bool isBlackNote (int note)
    {
        switch (((note % 12) + 12) % 12)
        {
            case 1: case 3: case 6: case 8: case 10: return true;
            default: return false;
        }
    }

    void paintPiano (juce::Graphics& g, juce::Rectangle<float> area)
    {
        const int first = 48;   // C3
        const int last = 83;    // B5
        int whiteCount = 0;

        for (int n = first; n <= last; ++n)
            if (! isBlackNote (n))
                ++whiteCount;

        const float whiteW = area.getWidth() / (float) juce::jmax (1, whiteCount);
        int wi = 0;

        for (int n = first; n <= last; ++n)
        {
            if (isBlackNote (n))
                continue;

            const auto key = juce::Rectangle<float> (area.getX() + (float) wi * whiteW,
                                                      area.getY(), whiteW - 1.0f, area.getHeight());
            const bool on = engine.isMidiInputNoteActive (deviceId, n);
            g.setColour (on ? SCol::primary : juce::Colour (0xffe8edf3));
            g.fillRoundedRectangle (key, 2.0f);
            g.setColour (SCol::bg.withAlpha (0.55f));
            g.drawRoundedRectangle (key.reduced (0.5f), 2.0f, 1.0f);
            ++wi;
        }

        wi = 0;

        for (int n = first; n <= last; ++n)
        {
            if (! isBlackNote (n))
            {
                ++wi;
                continue;
            }

            const float x = area.getX() + (float) wi * whiteW - whiteW * 0.32f;
            const auto key = juce::Rectangle<float> (x, area.getY(), whiteW * 0.64f, area.getHeight() * 0.62f);
            const bool on = engine.isMidiInputNoteActive (deviceId, n);
            g.setColour (on ? SCol::tertiary : juce::Colour (0xff141a20));
            g.fillRoundedRectangle (key, 2.0f);
            g.setColour (SCol::bg.withAlpha (0.5f));
            g.drawRoundedRectangle (key.reduced (0.5f), 2.0f, 1.0f);
        }

        g.setColour (SCol::muted);
        g.setFont (uiFont (10.0f));
        wi = 0;
        for (int n = first; n <= last; ++n)
        {
            if (isBlackNote (n)) continue;
            if (n % 12 == 0)
            {
                const float x = area.getX() + (float) wi * whiteW;
                g.drawText ("C" + juce::String (n / 12 - 1), (int) x, (int) area.getBottom() + 3, (int) (whiteW * 2.0f), 13,
                            juce::Justification::centredLeft);
            }
            ++wi;
        }
    }

    void loadSettings (const Engine::MidiInputSettings& s)
    {
        transposeBox.setSelectedId (juce::jlimit (-24, 24, s.transposeSemitones) + 25, juce::dontSendNotification);
        channelBox.setSelectedId (juce::jlimit (0, 16, s.channelFilter) + 1, juce::dontSendNotification);
        blockNotesBtn.setToggleState (s.blockNotes, juce::dontSendNotification);
        blockCcBtn.setToggleState (s.blockCc, juce::dontSendNotification);
        blockPitchBtn.setToggleState (s.blockPitch, juce::dontSendNotification);
        blockProgramBtn.setToggleState (s.blockProgram, juce::dontSendNotification);
        blockClockBtn.setToggleState (s.blockClock, juce::dontSendNotification);
        blockSysexBtn.setToggleState (s.blockSysex, juce::dontSendNotification);
    }

    void apply()
    {
        Engine::MidiInputSettings s;
        s.transposeSemitones = juce::jlimit (-24, 24, transposeBox.getSelectedId() - 25);
        s.channelFilter = juce::jlimit (0, 16, channelBox.getSelectedId() - 1);
        s.blockNotes = blockNotesBtn.getToggleState();
        s.blockCc = blockCcBtn.getToggleState();
        s.blockPitch = blockPitchBtn.getToggleState();
        s.blockProgram = blockProgramBtn.getToggleState();
        s.blockClock = blockClockBtn.getToggleState();
        s.blockSysex = blockSysexBtn.getToggleState();
        engine.setMidiInputSettings (deviceId, s);
        repaint();
    }

    void nudgeTranspose (int delta)
    {
        int current = transposeBox.getSelectedId() - 25;
        if (current < -24 || current > 24) current = 0;
        current = juce::jlimit (-24, 24, current + delta);
        transposeBox.setSelectedId (current + 25, juce::dontSendNotification);
        apply();
    }

    void timerCallback() override
    {
        repaint();
    }

    Engine& engine;
    juce::String deviceId, deviceName;
    juce::ComboBox transposeBox, channelBox;
    juce::TextButton octDown { "Oct -" }, octUp { "Oct +" };
    juce::ToggleButton blockNotesBtn, blockCcBtn, blockPitchBtn, blockProgramBtn, blockClockBtn, blockSysexBtn;
    juce::TextButton panicButton { "All notes off" };
    juce::TextButton resetButton { "Reset input" };
    juce::TextButton closeButton { "Close" };
};

//==============================================================================
class MidiOutputSettingsPanel : public juce::Component
{
public:
    MidiOutputSettingsPanel (Engine& e, juce::String id, juce::String name)
        : engine (e), deviceId (std::move (id)), deviceName (std::move (name))
    {
        setOpaque (true);
        setSize (520, 300);

        toggle.setButtonText ("Enable this MIDI output");
        toggle.setColour (juce::ToggleButton::textColourId, SCol::text);
        toggle.setColour (juce::ToggleButton::tickColourId, SCol::primary);
        toggle.setClickingTogglesState (true);
        toggle.setToggleState (engine.isMidiOutputDeviceActive (deviceId), juce::dontSendNotification);
        toggle.onClick = [this]
        {
            engine.toggleMidiOutputDevice (deviceId);
            toggle.setToggleState (engine.isMidiOutputDeviceActive (deviceId), juce::dontSendNotification);
            repaint();
        };
        addAndMakeVisible (toggle);

        stylePopupButton (closeButton, SCol::surface, SCol::text);
        closeButton.onClick = [this]
        {
            if (onClose)
                onClose();
        };
        addAndMakeVisible (closeButton);
    }

    std::function<void()> onClose;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (SCol::panel);

        g.setColour (SCol::text);
        g.setFont (uiFont (16.0f, true));
        g.drawText ("MIDI output settings", 20, 12, 420, 24, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText (deviceName, 20, 38, 480, 18, juce::Justification::centredLeft, true);

        const bool active = engine.isMidiOutputDeviceActive (deviceId);
        g.setColour (active ? SCol::success : SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawText (active ? "This output is ON" : "This output is OFF",
                    20, 106, 460, 18, juce::Justification::centredLeft);

        g.setColour (SCol::surface.withAlpha (0.55f));
        g.fillRoundedRectangle (20.0f, 136.0f, 480.0f, 108.0f, 8.0f);

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawFittedText ("Click an output in the MIDI devices list on the left to turn it on or off. You can enable more than one output: every MIDI Out node sends its MIDI to all enabled outputs. Double-click any input or output device for its settings.",
                          36, 150, 448, 82, juce::Justification::topLeft, 4);
    }

    void resized() override
    {
        toggle.setBounds (20, 76, 300, 24);
        closeButton.setBounds (424, 254, 76, 30);
    }

private:
    Engine& engine;
    juce::String deviceId, deviceName;
    juce::ToggleButton toggle;
    juce::TextButton closeButton { "Close" };
};

//==============================================================================
class ConnectPhonePanel : public juce::Component,
                          private juce::Timer
{
public:
    explicit ConnectPhonePanel (AndroidLink& l) : link (l)
    {
        setOpaque (true);
        setSize (780, 540);

        stylePopupButton (refreshButton, SCol::primary.withAlpha (0.20f), SCol::primary);
        stylePopupButton (nextAddressButton, SCol::surface, SCol::text);
        stylePopupButton (forgetButton, SCol::danger.withAlpha (0.16f), SCol::danger);
        stylePopupButton (closeButton, SCol::surface, SCol::text);

        refreshButton.onClick = [this]
        {
            link.refreshPairingCode();
            repaint();
        };
        addAndMakeVisible (refreshButton);

        nextAddressButton.onClick = [this]
        {
            auto addresses = AndroidLink::allAddresses();
            if (addresses.isEmpty())
                addresses.add ("127.0.0.1");
            addressIndex = (addressIndex + 1) % addresses.size();
            resized();
            repaint();
        };
        addAndMakeVisible (nextAddressButton);

        forgetButton.onClick = [this]
        {
            const auto result = juce::NativeMessageBox::showOkCancelBox (
                juce::MessageBoxIconType::WarningIcon, "Forget paired phones",
                "Remove every saved phone token? Phones will need to scan the QR code again.",
                this, nullptr);

            if (result)
            {
                link.forgetPhones();
                repaint();
            }
        };
        addAndMakeVisible (forgetButton);

        closeButton.onClick = [this]
        {
            if (onClose)
                onClose();
        };
        addAndMakeVisible (closeButton);

        resized();
        startTimerHz (4);
    }

    std::function<void()> onClose;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (SCol::panel);

        g.setColour (SCol::text);
        g.setFont (uiFont (17.0f, true));
        g.drawText ("Connect phone", 24, 12, 500, 24, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawText ("Double-click Phone controller in the left sidebar to open this panel. Click outside to close.",
                    24, 38, 730, 18, juce::Justification::centredLeft, true);

        auto addresses = AndroidLink::allAddresses();
        if (addresses.isEmpty())
            addresses.add ("127.0.0.1");
        addressIndex = juce::jlimit (0, addresses.size() - 1, addressIndex);
        const auto host = addresses[addressIndex];
        const auto code = link.getPairingCode();
        const int secondsLeft = link.getPairingSecondsLeft();
        const auto payload = link.buildQrPayload (host);
        const bool connected = link.hasClient();

        const juce::Rectangle<int> qrArea (24, 76, 240, 240);
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (qrArea.toFloat(), 14.0f);

        try
        {
            const auto qr = qrcodegen::QrCode::encodeText (payload.toRawUTF8(), qrcodegen::QrCode::Ecc::MEDIUM);
            const int n = qr.getSize();
            const int modules = n + 8;
            const float cell = 204.0f / (float) modules;
            const float x0 = (float) qrArea.getX() + ((float) qrArea.getWidth() - cell * (float) modules) * 0.5f;
            const float y0 = (float) qrArea.getY() + ((float) qrArea.getHeight() - cell * (float) modules) * 0.5f;

            g.setColour (juce::Colours::black);

            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                    if (qr.getModule (x, y))
                        g.fillRect (x0 + (float) (x + 4) * cell, y0 + (float) (y + 4) * cell,
                                    cell + 0.35f, cell + 0.35f);
        }
        catch (...)
        {
            g.setColour (SCol::muted);
            g.setFont (uiFont (12.0f));
            g.drawText ("QR could not be generated", qrArea, juce::Justification::centred);
        }

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawFittedText ("Scan this QR in MIDI Surface, or enter the address, port and short-lived code under Enter IP & code manually.",
                          24, 324, 240, 56, juce::Justification::centredTop, 3);

        const int x = 300;
        const int textW = juce::jmax (300, getWidth() - 24 - x);

        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("DESKTOP ADDRESS", x, 72, 300, 16, juce::Justification::centredLeft);

        g.setColour (SCol::text);
        g.setFont (uiFont (22.0f, true));
        g.drawText (host, x, 88, 300, 30, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawText ("Port " + juce::String (AndroidLink::port) + "  " + kDot + "  Protocol v1  " + kDot + "  TCP / IPv4 LAN",
                    x, 124, textW, 18, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("SHORT-LIVED PAIRING CODE", x, 158, 300, 16, juce::Justification::centredLeft);

        g.setColour (SCol::accent);
        g.setFont (uiFont (34.0f, true));
        const auto spaced = code.length() >= 6 ? code.substring (0, 3) + " " + code.substring (3, 6) : code;
        g.drawText (spaced, x, 172, 220, 46, juce::Justification::centredLeft);

        const int mins = secondsLeft / 60;
        const int secs = secondsLeft % 60;
        const auto countdown = "expires in " + juce::String (mins) + ":" + juce::String (secs).paddedLeft ('0', 2);
        g.setColour (secondsLeft <= 15 ? SCol::danger : SCol::muted);
        g.setFont (uiFont (12.5f, secondsLeft <= 15));
        g.drawText (countdown, x + 224, 186, 200, 20, juce::Justification::centredLeft);

        g.setColour (connected ? SCol::success : SCol::muted);
        g.fillEllipse ((float) x, 244.0f, 9.0f, 9.0f);
        g.setFont (uiFont (13.0f, connected));
        const auto status = connected
            ? (link.clientUsesLinkValues() ? "Phone connected - layout and values live over Wi-Fi" : "Phone connected")
            : "Waiting for a phone";
        g.drawText (status, x + 16, 236, textW - 16, 24, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        const int tokens = link.getTokenCount();
        juce::String second = tokens > 0 ? (juce::String (tokens) + (tokens == 1 ? " phone token stored" : " phone tokens stored"))
                                         : juce::String ("No phones paired yet");
        if (addresses.size() > 1)
            second << "  " << kDot << "  " << juce::String (addressIndex + 1) + " of " + juce::String (addresses.size()) + " addresses";
        g.drawText (second, x, 262, textW, 18, juce::Justification::centredLeft);

        g.setColour (SCol::muted);
        g.setFont (uiFont (11.5f));
        g.drawFittedText ("In MIDI Surface choose Use Surface desktop. Use the same Wi-Fi, or a USB tethering cable connection. The code rotates every 2 minutes; the QR contains only this short-lived code and never a stored token. USB cable: turn on USB tethering on the phone, then use Next address if the USB network address is not shown. If the phone cannot connect, allow Surface through Windows Firewall on Private networks (TCP 47832 and UDP 47833) and avoid guest or AP-isolated Wi-Fi.",
                          x, 296, textW, 112, juce::Justification::topLeft, 5);
    }

    void resized() override
    {
        nextAddressButton.setVisible (AndroidLink::allAddresses().size() > 1);
        nextAddressButton.setBounds (612, 86, 144, 28);
        refreshButton.setBounds (300, 488, 118, 30);
        forgetButton.setBounds (426, 488, 196, 30);
        closeButton.setBounds (640, 488, 108, 30);
    }

private:
    void timerCallback() override
    {
        repaint();
    }

    AndroidLink& link;
    int addressIndex = 0;
    juce::TextButton refreshButton { "New code" };
    juce::TextButton nextAddressButton { "Next address" };
    juce::TextButton forgetButton { "Forget paired phones" };
    juce::TextButton closeButton { "Close" };
};

void MainComponent::openMidiInputSettingsForDevice (const juce::String& deviceId, const juce::String& deviceName)
{
    if (deviceId.isEmpty())
        return;

    auto panel = std::make_unique<MidiInputSettingsPanel> (engine, deviceId, deviceName);
    panel->onClose = [this] { closePopup(); };
    showPopup (std::move (panel));
}

void MainComponent::openMidiInputSettings (int nodeId)
{
    auto* midiNode = dynamic_cast<MidiInputNode*> (engine.findNode (nodeId));

    if (midiNode == nullptr || engine.findNode (nodeId) == nullptr)
        return;

    openMidiInputSettingsForDevice (midiNode->getDeviceId(), engine.findNode (nodeId)->getName());
}

void MainComponent::openMidiOutputSettings (const juce::String& deviceId, const juce::String& deviceName)
{
    auto panel = std::make_unique<MidiOutputSettingsPanel> (engine, deviceId, deviceName);
    panel->onClose = [this] { closePopup(); };
    showPopup (std::move (panel));
}

void MainComponent::openConnectPhonePopup()
{
    if (link == nullptr)
        return;

    auto panel = std::make_unique<ConnectPhonePanel> (*link);
    panel->onClose = [this] { closePopup(); };
    showPopup (std::move (panel));
}

void MainComponent::showPopup (std::unique_ptr<juce::Component> content)
{
    if (popupHost != nullptr)
        popupHost.reset();

    popupHost = std::make_unique<PopupHost>();
    popupHost->setContent (std::move (content));
    popupHost->onOutsideClick = [this] { closePopup(); };
    stage.addAndMakeVisible (*popupHost);
    popupHost->setBounds (stage.getLocalBounds());
    popupHost->toFront (true);
    popupHost->grabKeyboardFocus();
}

void MainComponent::closePopup()
{
    if (popupHost == nullptr)
        return;

    popupHost.reset();
    grabKeyboardFocus();
}

//==============================================================================
MainComponent::MainComponent (Engine& e)
    : engine (e)
{
    installCrashHandler();
    Theme::load();
    applyTheme (AppConfig::get().lightMode);

    if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        look->refreshColours();

    engine.setMidiChannelFilter (AppConfig::get().midiChannelFilter);
    engine.setMidiTranspose (AppConfig::get().midiTranspose);
    engine.setVelocityCurve (AppConfig::get().velocityCurve);
    engine.setFollowExternalClock (AppConfig::get().followClock);
    engine.setSendMidiClock (AppConfig::get().sendClock);
    engine.setCountInBars (AppConfig::get().countInBars);

    // the 1280 x 800 stage: scaled as a whole in resized()
    addAndMakeVisible (stage);
    stage.setBounds (0, 0, 1280, 800);

    header.onMenu = [this] (int index) { showTabMenu (index, &header); };
    header.onPerformanceMode = [this] (bool enabled) { applyPerformanceMode (enabled, true); };
    header.onPanic = [this] { engine.panic(); };
   #if JUCE_WINDOWS
    header.setNativeWindowControls (true);
   #endif
    stage.addAndMakeVisible (header);

    sidebar.onSelect = [this] (int index)
    {
        static const int tabForItem[] { wiring, visual, mix, rhythm, settings };
        if (juce::isPositiveAndBelow (index, 5))
            setTab (tabForItem[index]);
    };
    sidebar.setCollapsed (AppConfig::get().sidebarCollapsed);
    sidebar.onToggleCollapse = [this]
    {
        AppConfig::get().sidebarCollapsed = ! AppConfig::get().sidebarCollapsed;
        AppConfig::get().save();
        sidebar.setCollapsed (AppConfig::get().sidebarCollapsed);
        resized();
    };
    sidebar.onPhoneDoubleClick = [this] { openConnectPhonePopup(); };
    sidebar.onMidiDeviceClick = [this] (int index)
    {
        if (! juce::isPositiveAndBelow (index, cachedMidiDeviceIds.size())
            || ! juce::isPositiveAndBelow (index, cachedMidiDeviceInputs.size()))
            return;

        const auto identifier = cachedMidiDeviceIds[index];

        if (cachedMidiDeviceInputs[index])
        {
            auto& devices = engine.deviceManager();
            devices.setMidiInputDeviceEnabled (identifier,
                                               ! devices.isMidiInputDeviceEnabled (identifier));
        }
        else
        {
            engine.toggleMidiOutputDevice (identifier);
        }

        lastMidiDeviceRefreshMs = 0;
    };
    sidebar.onMidiDeviceDoubleClick = [this] (int index)
    {
        if (! juce::isPositiveAndBelow (index, cachedMidiDeviceIds.size())
            || ! juce::isPositiveAndBelow (index, cachedMidiDeviceInputs.size()))
            return;

        const auto identifier = cachedMidiDeviceIds[index];
        juce::String name = juce::isPositiveAndBelow (index, cachedMidiDeviceNames.size())
                                ? cachedMidiDeviceNames[index] : identifier;
        if (name.startsWith ("IN   ") || name.startsWith ("OUT  "))
            name = name.substring (5);

        if (cachedMidiDeviceInputs[index])
            openMidiInputSettingsForDevice (identifier, name);
        else
            openMidiOutputSettings (identifier, name);
    };
    stage.addAndMakeVisible (sidebar);

    stage.addAndMakeVisible (statusBar);

    graphView = std::make_unique<GraphView> (engine);
    graphView->onOpenEditor = [this] (int nodeId) { openPluginEditor (nodeId); };
    graphView->onOpenMidiInputSettings = [this] (int nodeId) { openMidiInputSettings (nodeId); };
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
    stage.addChildComponent (*graphView);

    mixView = std::make_unique<MixView> (engine);
    stage.addChildComponent (*mixView);

    rhythmView = std::make_unique<RhythmView> (engine);
    stage.addChildComponent (*rhythmView);

    visualView = std::make_unique<VisualView> (engine);
    visualView->onFineFadersChanged = [this] (int mode)
    {
        if (link != nullptr)
            link->sendFineFadersToPhone (mode);
    };
    visualView->onOpenEditor = [this] (int nodeId) { openPluginEditor (nodeId); };
    visualView->onLayoutChanged = [this]
    {
        sessionModified = true;

        if (link == nullptr)
            return;

        link->bumpRevision();
        refreshAndroidLayout();
    };

    visualView->onPhoneLearned = [this] (const juce::String& id, int ch, int cc)
    {
        if (link == nullptr)
            return;

        link->bumpRevision();
        refreshAndroidLayout();
        link->sendLearned (id, ch, cc);
    };
    stage.addChildComponent (*visualView);

    settingsView = std::make_unique<SettingsView> (engine);
    settingsView->onSaveSession = [this] (bool saveAs) { saveSession (saveAs); };
    settingsView->onLoadSession = [this] { loadSession(); };
    settingsView->onNewSession = [this] { newSession(); };
    settingsView->onResetData = [] { juce::JUCEApplicationBase::quit(); };
    settingsView->onPluginOnTopChanged = [this]
    {
        const bool onTop = AppConfig::get().pluginWindowsOnTop;

        for (auto& entry : pluginWindows)
            entry.second->setAlwaysOnTop (onTop);
    };
    settingsView->onPluginFitChanged = [this]
    {
        const bool fit = AppConfig::get().fitPluginWindows;

        for (auto& entry : pluginWindows)
            entry.second->setFitToScreen (fit);
    };
    settingsView->onThemeChanged = [this]
    {
        if (auto* host = dynamic_cast<WindowHost*> (getTopLevelComponent()))
            host->setWindowLightTheme (AppConfig::get().lightMode);
        header.setPerformanceMode (AppConfig::get().performanceMode);
    };
    stage.addChildComponent (*settingsView);

    engine.onGraphChanged = [this]
    {
        sessionModified = true;
        refreshAll();
    };

    // MIDI Surface link (LINK-PROTOCOL v1)
    link = std::make_unique<AndroidLink>();
    settingsView->setAndroidLink (link.get());
    {
        AndroidLink::Sink sink;
        juce::Component::SafePointer<MainComponent> safe (this);

        sink.buildLayout = [this]
        {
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
        sink.onMod = [safe] (int channel, int value)
        {
            juce::MessageManager::callAsync ([safe, channel, value]
            {
                if (safe != nullptr)
                    safe->engine.injectMidiMessage (juce::MidiMessage::controllerEvent (
                        juce::jlimit (1, 16, channel), 1, juce::jlimit (0, 127, value)));
            });
        };
        sink.onPitch = [safe] (int channel, int value)
        {
            juce::MessageManager::callAsync ([safe, channel, value]
            {
                if (safe != nullptr)
                    safe->engine.injectMidiMessage (juce::MidiMessage::pitchWheel (
                        juce::jlimit (1, 16, channel), juce::jlimit (0, 16383, value)));
            });
        };
        sink.onFineFaders = [safe] (int mode)
        {
            juce::MessageManager::callAsync ([safe, mode]
            {
                if (safe != nullptr)
                    safe->visualView->setFineFadersMode (mode, false);
            });
        };
        sink.getFineFaders = [this] { return AppConfig::get().fineFaders; };
        sink.onTranspose = [safe] (int semitones)
        {
            juce::MessageManager::callAsync ([safe, semitones]
            {
                if (safe == nullptr)
                    return;

                const int value = juce::jlimit (-24, 24, semitones);
                safe->engine.setMidiTranspose (value);
                AppConfig::get().midiTranspose = value;
                AppConfig::get().save();

                if (safe->settingsView != nullptr)
                {
                    safe->settingsView->refresh();
                    safe->settingsView->repaint();
                }
            });
        };
        sink.getTranspose = [this] { return engine.getMidiTranspose(); };
        sink.onExpression = [safe] (int channel, int value)
        {
            juce::MessageManager::callAsync ([safe, channel, value]
            {
                if (safe != nullptr)
                    safe->engine.injectMidiMessage (juce::MidiMessage::controllerEvent (
                        juce::jlimit (1, 16, channel), 11, juce::jlimit (0, 127, value)));
            });
        };
        sink.onNoteOn = [safe] (int channel, int note, int velocity)
        {
            juce::MessageManager::callAsync ([safe, channel, note, velocity]
            {
                if (safe != nullptr)
                    safe->engine.injectMidiMessage (juce::MidiMessage::noteOn (
                        juce::jlimit (1, 16, channel), juce::jlimit (0, 127, note),
                        (juce::uint8) juce::jlimit (1, 127, velocity)));
            });
        };
        sink.onNoteOff = [safe] (int channel, int note)
        {
            juce::MessageManager::callAsync ([safe, channel, note]
            {
                if (safe != nullptr)
                    safe->engine.injectMidiMessage (juce::MidiMessage::noteOff (
                        juce::jlimit (1, 16, channel), juce::jlimit (0, 127, note)));
            });
        };
        sink.onMetronome = [safe] (bool on, double bpm)
        {
            juce::MessageManager::callAsync ([safe, on, bpm]
            {
                if (safe == nullptr)
                    return;

                safe->engine.setMetronomeOn (on);
                safe->engine.setBpm (juce::jlimit (30.0, 300.0, bpm));

                if (safe->settingsView != nullptr)
                    safe->settingsView->refresh();
            });
        };
        sink.onMetronomeSettings = [safe] (const juce::String& style, double clickVolume,
                                            double patternVolume, bool patternEnabled)
        {
            juce::MessageManager::callAsync ([safe, style, clickVolume, patternVolume, patternEnabled]
            {
                if (safe == nullptr)
                    return;

                if (style.isNotEmpty() && safe->engine.getMetronomeStyles().contains (style))
                    safe->engine.setMetronomeStyle (style);

                safe->engine.setClickVolume ((float) juce::jlimit (0.0, 1.5, clickVolume));
                safe->engine.setPatternVolume ((float) juce::jlimit (0.0, 1.5, patternVolume));
                safe->engine.setPatternEnabled (patternEnabled);

                if (safe->settingsView != nullptr)
                    safe->settingsView->refresh();
            });
        };
        sink.getMetronomeOn = [this] { return engine.isMetronomeOn(); };
        sink.getMetronomeBpm = [this] { return engine.getBpm(); };
        sink.getMetronomeStyle = [this] { return engine.getMetronomeStyle(); };
        sink.getMetronomeStyles = [this] { return engine.getMetronomeStyles(); };
        sink.getClickVolume = [this] { return (double) engine.getClickVolume(); };
        sink.getPatternVolume = [this] { return (double) engine.getPatternVolume(); };
        sink.isPatternEnabled = [this] { return engine.isPatternEnabled(); };
        sink.buildRhythmState = [this]
        {
            const juce::ScopedLock cacheLock (androidCacheLock);
            return androidRhythmStateCache;
        };
        sink.buildRhythmLibrary = [this]
        {
            const juce::ScopedLock cacheLock (androidCacheLock);
            return androidRhythmLibraryCache;
        };
        sink.onRhythm = [safe] (const juce::String& line)
        {
            juce::MessageManager::callAsync ([safe, line]
            {
                if (safe == nullptr || safe->rhythmView == nullptr || safe->link == nullptr)
                    return;

                const auto parsed = juce::JSON::parse (line);

                if (! parsed.isObject())
                    return;

                if (parsed.getProperty ("action", {}).toString() == "library")
                {
                    safe->link->send (safe->rhythmView->buildLinkLibraryJson());
                    return;
                }

                safe->rhythmView->handleLinkAction (line);
            });
        };

        if (rhythmView != nullptr)
        {
            rhythmView->ensureLibraryScanned();
            const juce::ScopedLock cacheLock (androidCacheLock);
            androidRhythmStateCache = rhythmView->buildLinkStateJson();
            androidRhythmLibraryCache = rhythmView->buildLinkLibraryJson();
            cachedRhythmLibraryRev = rhythmView->getLibraryRevision();
        }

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

    bool opened = false;
    const auto recoveryFile = engine.getAutosaveFile();

    if (engine.lastExitWasCrash() && recoveryFile.existsAsFile()
        && juce::NativeMessageBox::showOkCancelBox (
               juce::MessageBoxIconType::QuestionIcon,
               "Recover the last session?",
               "Surface did not close normally. Open the most recent autosaved session? Your saved session file will not be changed.",
               this, nullptr))
    {
        juce::String error;

        if (engine.loadSession (recoveryFile, error))
        {
            opened = true;
            juce::Logger::writeToLog ("[surface] recovered autosaved rig");
        }
        else
        {
            juce::Logger::writeToLog ("[surface] autosave recovery failed: " + error);
            juce::NativeMessageBox::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon, "Recovery failed", error, this);
        }
    }

    if (! opened)
    {
        const juce::File lastSession (AppConfig::get().lastSessionFile);

        if (lastSession.existsAsFile())
        {
            juce::String error;

            if (engine.loadSession (lastSession, error))
            {
                opened = true;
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

    if (opened)
    {
        header.setRigTitle (sessionFile != juce::File()
                                ? sessionFile.getFileNameWithoutExtension()
                                : juce::String ("Recovered session"));
        sessionModified = false;
        engine.clearUnsavedSessionChanges();
    }

    restyleTree (*this);

    // a file passed on the command line (.srf, .surface, .ivory) wins over the last session
    if (pendingOpenFile().isNotEmpty())
    {
        const juce::File wanted (pendingOpenFile());
        pendingOpenFile() = {};
        openSessionFile (wanted, true);
    }

    applyPerformanceMode (AppConfig::get().performanceMode, false);
    setTab (juce::jlimit (0, 4, AppConfig::get().lastTab));
    setWantsKeyboardFocus (true);
    startTimerHz (12);

    if (! AppConfig::get().welcomeSeen)
        showWelcome();

    // diagnostics for screenshots: SURFACE_DIAG_TAB=visual|mix|wiring|settings[:n]|plugins|welcome
    const auto diagTab = juce::SystemStats::getEnvironmentVariable ("SURFACE_DIAG_TAB", {});

    if (diagTab.isNotEmpty())
    {
        const auto name = diagTab.upToFirstOccurrenceOf (":", false, false).toLowerCase();
        const int arg = diagTab.contains (":") ? diagTab.fromFirstOccurrenceOf (":", false, false).getIntValue() : -1;

        if (name == "plugins")       openDeviceBrowser();
        else if (name == "welcome")  showWelcome();
        else if (name == "mix")      setTab (mix);
        else if (name == "wiring")   setTab (wiring);
        else if (name == "visual")   setTab (visual);
        else if (name == "rhythm")   setTab (rhythm);
        else if (name == "settings")
        {
            setTab (settings);

            if (arg >= 0)
                settingsView->openSection (arg);
        }
    }

    // diagnostics for popup screenshots: SURFACE_DIAG_POPUP=phone|input|output
    const auto diagPopup = juce::SystemStats::getEnvironmentVariable ("SURFACE_DIAG_POPUP", {});

    if (diagPopup == "phone")
    {
        openConnectPhonePopup();
    }
    else if (diagPopup == "input")
    {
        const auto inputs = juce::MidiInput::getAvailableDevices();
        if (! inputs.isEmpty())
            openMidiInputSettingsForDevice (inputs[0].identifier, inputs[0].name);
        else
            openMidiInputSettingsForDevice ("diag-input", "Example MIDI input");
    }
    else if (diagPopup == "output")
    {
        const auto outputs = juce::MidiOutput::getAvailableDevices();
        if (! outputs.isEmpty())
            openMidiOutputSettings (outputs[0].identifier, outputs[0].name);
        else
            openMidiOutputSettings ("diag-output", "Example MIDI output");
    }

    timerCallback();

    // SURFACE_DIAG_SHOT=<file.png>: render the 1280 x 800 stage straight to a PNG
    // (used to compare the screens with the design reference, no screen grab needed)
    const auto shotPath = juce::SystemStats::getEnvironmentVariable ("SURFACE_DIAG_SHOT", {});

    if (shotPath.isNotEmpty())
    {
        juce::Component::SafePointer<MainComponent> safeShot (this);
        juce::Timer::callAfterDelay (1600, [safeShot, shotPath]
        {
            if (safeShot == nullptr)
                return;

            juce::Logger::writeToLog ("[surface] diag: pre-snapshot vis=" + juce::String ((int) safeShot->visualView->isVisible())
                                      + " showing=" + juce::String ((int) safeShot->visualView->isShowing())
                                      + " bounds=" + safeShot->visualView->getBounds().toString()
                                      + " parentIsStage=" + juce::String ((int) (safeShot->visualView->getParentComponent() == &safeShot->stage))
                                      + " vvOpaque=" + juce::String ((int) safeShot->visualView->isOpaque())
                                      + " stageShowing=" + juce::String ((int) safeShot->stage.isShowing())
                                      + " settingsVis=" + juce::String ((int) safeShot->settingsView->isVisible()));
            const auto image = safeShot->createComponentSnapshot (safeShot->getLocalBounds(), false, 1.0f);
            {
                const auto one = safeShot->visualView->createComponentSnapshot (safeShot->visualView->getLocalBounds(), false, 1.0f);
                const juce::File f2 (shotPath + ".vis.png"); f2.deleteFile();
                if (auto s2 = std::unique_ptr<juce::FileOutputStream> (f2.createOutputStream())) { juce::PNGImageFormat png2; png2.writeImageToStream (one, *s2); }
            }            juce::Logger::writeToLog ("[surface] diag: main " + juce::String (safeShot->getWidth()) + "x" + juce::String (safeShot->getHeight())
                                      + " stage " + safeShot->stage.getBounds().toString()
                                      + " vis " + juce::String ((int) safeShot->visualView->isVisible())
                                      + " stageVisible " + juce::String ((int) safeShot->stage.isVisible())
                                      + " children " + juce::String (safeShot->stage.getNumChildComponents()));
            const juce::File out (shotPath);
            out.getParentDirectory().createDirectory();
            out.deleteFile();

            if (auto stream = std::unique_ptr<juce::FileOutputStream> (out.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
            }

            juce::Logger::writeToLog ("[surface] diag snapshot written: " + out.getFullPathName());

            if (juce::SystemStats::getEnvironmentVariable ("SURFACE_DIAG_QUIT", {}) == "1")
                if (auto* app = juce::JUCEApplication::getInstance())
                    app->systemRequestedQuit();
        });
    }}

MainComponent::~MainComponent()
{
    popupHost.reset();
    engine.onGraphChanged = nullptr;
    pluginWindows.clear();
}

void MainComponent::setTab (int index)
{
    currentTab = juce::jlimit (0, 4, index);
    AppConfig::get().lastTab = currentTab;
    static const int itemForTab[] { 1, 2, 0, 4, 3 };
    sidebar.setSelected (itemForTab[currentTab]);

    graphView->setVisible (currentTab == wiring);
    mixView->setVisible (currentTab == mix);
    rhythmView->setVisible (currentTab == rhythm);
    visualView->setVisible (currentTab == visual);
    settingsView->setVisible (currentTab == settings);

    if (currentTab == mix)
    {
        mixView->rebuild();
        if (mixView != nullptr)
            mixView->refresh();
    }

    if (currentTab == rhythm)
        rhythmView->refresh();

    if (currentTab == visual)
        visualView->refresh();

    if (currentTab == settings)
        settingsView->refresh();

    juce::Component* page = currentTab == wiring ? (juce::Component*) graphView.get()
                          : currentTab == mix ? (juce::Component*) mixView.get()
                          : currentTab == rhythm ? (juce::Component*) rhythmView.get()
                          : currentTab == visual ? (juce::Component*) visualView.get()
                          : (juce::Component*) settingsView.get();

    if (page != nullptr)
    {
        if (AppConfig::get().animationsOn)
            new PageFade (page, 120);
        else
            page->setAlpha (1.0f);
    }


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

    if (currentTab == rhythm)
        rhythmView->refresh();

    if (currentTab == visual)
        visualView->refresh();

    if (currentTab == settings)
        settingsView->refresh();
}

void MainComponent::applyPerformanceMode (bool enabled, bool saveToConfig)
{
    auto& config = AppConfig::get();
    config.performanceMode = enabled;

    if (saveToConfig)
        config.save();

    header.setPerformanceMode (enabled);

#if JUCE_WINDOWS
    // Give Surface's audio/UI threads first claim on CPU time while playing.
    SetPriorityClass (GetCurrentProcess(), enabled ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
#endif

    if (rhythmView != nullptr)
        rhythmView->repaint();

    if (visualView != nullptr)
        visualView->repaint();

    juce::Logger::writeToLog (juce::String ("[surface] performance mode: ") + (enabled ? "ON" : "OFF"));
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
    static bool logged = false; if (! logged) { logged = true; juce::Logger::writeToLog ("[surface] diag: MainComponent::paint bg=" + SCol::bg.toString() + " clip=" + g.getClipBounds().toString()); }
    g.fillAll (SCol::bg);
}

void MainComponent::resized()
{
    const int W = juce::jmax (1, getWidth());
    const int H = juce::jmax (1, getHeight());

    // resizing reflows the interface: nothing is scaled or zoomed
    stage.setTransform (juce::AffineTransform());
    stage.setBounds (0, 0, W, H);

    header.setBounds (0, 0, W, 36);

    const bool collapsed = AppConfig::get().sidebarCollapsed;
    const int sidebarW = collapsed ? 56 : 180;
    sidebar.setCollapsed (collapsed);
    sidebar.setBounds (0, 36, sidebarW, juce::jmax (100, H - 64));

    const juce::Rectangle<int> content (sidebarW, 36, juce::jmax (100, W - sidebarW), juce::jmax (100, H - 64));
    graphView->setBounds (content);
    mixView->setBounds (content);
    rhythmView->setBounds (content);
    visualView->setBounds (content);
    settingsView->setBounds (content);

    statusBar.setBounds (0, juce::jmax (0, H - 28), W, 28);

    if (deviceBrowser != nullptr)
        deviceBrowser->setBounds (0, 0, W, H);

    if (welcomeDialog != nullptr)
        welcomeDialog->setBounds (0, 0, W, H);

    if (popupHost != nullptr)
        popupHost->setBounds (stage.getLocalBounds());
}

bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    if (popupHost != nullptr)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            closePopup();
            return true;
        }

        return false;
    }

    const auto mods = key.getModifiers();

    if (key == juce::KeyPress (juce::KeyPress::F1Key) || key.getTextCharacter() == '?')
    {
        setTab (settings);
        settingsView->openSection (7);
        return true;
    }

    if (mods.isCommandDown())
    {
        const int code = key.getKeyCode();

        if (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey)
        {
            const int direction = key == juce::KeyPress::rightKey ? 1 : -1;
            setTab ((currentTab + direction + 5) % 5);
            return true;
        }

        if (code == 'K' || code == 'k')
        {
            setTab (visual);
            visualView->setKeyboardVisible (! AppConfig::get().keyboardVisible);
            return true;
        }

        if (code == 'S' || code == 's') { saveSession (mods.isShiftDown()); return true; }
        if (code == 'O' || code == 'o') { loadSession(); return true; }
        if (code == 'N' || code == 'n') { newSession(); return true; }
        if (code == 'P' || code == 'p') { openDeviceBrowser(); return true; }

        if (code == 'Q' || code == 'q')
        {
            if (auto* app = juce::JUCEApplication::getInstance())
                app->systemRequestedQuit();

            return true;
        }

        if (code == 'D' || code == 'd')
        {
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

        if (code == 'E' || code == 'e')
        {
            setTab (visual);
            visualView->setEditMode (! visualView->isEditing());
            return true;
        }
    }

    if (key.getTextCharacter() == ' ' && ! visualView->isEditing()
        && ! dynamic_cast<juce::TextEditor*> (getCurrentlyFocusedComponent()))
    {
        if (engine.areRhythmKitsLoaded())
        {
            // Styles loaded: Space is the style transport only. The metronome
            // is left exactly as it was.
            if (engine.isRhythmStopPending())
            {
                engine.setRhythmPlaying (true);
                juce::Logger::writeToLog ("[surface] space: cancelled pending stop");
            }
            else if (engine.isRhythmPlaying())
            {
                engine.requestRhythmStop();
                juce::Logger::writeToLog ("[surface] space: stop styles requested (metronome untouched)");
            }
            else if (engine.getRhythmStyle() != nullptr)
            {
                engine.disarmRhythmSyncStart();
                engine.setRhythmPlaying (true);
                juce::Logger::writeToLog ("[surface] space: start styles (metronome untouched)");
            }
        }
        else
        {
            // Styles unloaded: Space toggles the metronome only.
            engine.setMetronomeOn (! engine.isMetronomeOn());
        }

        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        if (deviceBrowser != nullptr && deviceBrowser->isVisible())
        {
            deviceBrowser->setVisible (false);
            sidebar.setSelected (currentTab == wiring ? 0 : currentTab == visual ? 1
                                      : currentTab == mix ? 2 : currentTab == rhythm ? 3 : 4);
            return true;
        }

        if (visualView->isEditing())
        {
            visualView->setEditMode (false);
            return true;
        }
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

            sidebar.setSelected (currentTab == wiring ? 0 : currentTab == visual ? 1
                                      : currentTab == mix ? 2 : currentTab == rhythm ? 3 : 4);
        };
        stage.addChildComponent (*deviceBrowser);
        restyleTree (*deviceBrowser);
    }

    sidebar.setSelected (-1);
    deviceBrowser->setBounds (0, 0, getWidth(), getHeight());
    deviceBrowser->show();
}

void MainComponent::showWelcome()
{
    if (welcomeDialog == nullptr)
    {
        welcomeDialog = std::make_unique<WelcomeDialog>();
        welcomeDialog->onContinue = [this] (bool light, bool starterLayout)
        {
            AppConfig::get().welcomeSeen = true;
            AppConfig::get().lightMode = light;
            AppConfig::get().save();

            applyTheme (light);

            if (auto* look = dynamic_cast<SurfaceLookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
                look->refreshColours();

            restyleTree (*this);

            if (mixView != nullptr)
                mixView->rebuild();

            if (starterLayout && visualView != nullptr)
                visualView->resetWidgets();

            if (welcomeDialog != nullptr)
                welcomeDialog->setVisible (false);

            repaint();
        };
        stage.addChildComponent (*welcomeDialog);
    }

    welcomeDialog->setBounds (0, 0, getWidth(), getHeight());
    welcomeDialog->setVisible (true);
    welcomeDialog->toFront (true);
    welcomeDialog->grabKeyboardFocus();
}

void MainComponent::showTabMenu (int menuIndex, juce::Component* anchor)
{
    juce::PopupMenu menu;

    switch (menuIndex)
    {
        case 0:
            menu.addItem (1, "New session");
            menu.addItem (2, "Open session...");
            menu.addItem (3, "Save");
            menu.addItem (4, "Save as...");
            menu.addSeparator();
            menu.addItem (5, "Quit");
            break;

        case 1:
            menu.addItem (10, "Edit layout", true, currentTab == visual && visualView->isEditing());
            menu.addItem (11, "Panic");
            break;

        case 2:
            menu.addItem (20, "Visual", true, currentTab == visual);
            menu.addItem (21, "Mix", true, currentTab == mix);
            menu.addItem (22, "Wiring", true, currentTab == wiring);
            menu.addItem (27, "Rhythm", true, currentTab == rhythm);
            menu.addItem (23, "Settings", true, currentTab == settings);
            menu.addSeparator();
            menu.addItem (24, "On-screen keyboard", true, AppConfig::get().keyboardVisible);
            menu.addItem (25, "Interface transitions and motion", true, AppConfig::get().animationsOn);
            menu.addItem (26, "Keep Surface on top", true, AppConfig::get().mainWindowOnTop);
            menu.addSeparator();
            menu.addItem (30, "Add plugin...");
            menu.addItem (31, "Audio settings");
            menu.addItem (32, "MIDI settings");
            menu.addItem (34, "Scan plugin folders");
            break;

        case 3:
            menu.addItem (50, "Welcome");
            menu.addItem (51, "Shortcuts");
            menu.addItem (52, "About");
            menu.addSeparator();
            menu.addItem (53, "Open log folder");
            break;

        default:
            break;
    }

    const auto screen = anchor != nullptr ? anchor->getScreenBounds() : getScreenBounds();
    const float scale = anchor != nullptr && anchor->getWidth() > 0
                            ? (float) screen.getWidth() / (float) anchor->getWidth() : 1.0f;
    const juce::Rectangle<int> area (screen.getX() + juce::roundToInt ((float) (190 + menuIndex * 58) * scale),
                                     screen.getBottom(),
                                     juce::jmax (10, juce::roundToInt (70.0f * scale)), 1);

    juce::Component::SafePointer<MainComponent> safe (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (area),
                        [safe] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        switch (result)
        {
            case 1: safe->newSession(); break;
            case 2: safe->loadSession(); break;
            case 3: safe->saveSession (false); break;
            case 4: safe->saveSession (true); break;
            case 5: if (auto* app = juce::JUCEApplication::getInstance()) app->systemRequestedQuit(); break;

            case 10:
                safe->setTab (visual);
                safe->visualView->setEditMode (! safe->visualView->isEditing());
                break;
            case 11: case 40: safe->engine.panic(); break;

            case 20: safe->setTab (visual); break;
            case 21: safe->setTab (mix); break;
            case 22: safe->setTab (wiring); break;
            case 27: safe->setTab (rhythm); break;
            case 23: safe->setTab (settings); break;
            case 24: safe->visualView->setKeyboardVisible (! AppConfig::get().keyboardVisible); break;
            case 25:
                AppConfig::get().animationsOn = ! AppConfig::get().animationsOn;
                AppConfig::get().save();
                break;
            case 26:
                if (auto* host = dynamic_cast<WindowHost*> (safe->getTopLevelComponent()))
                    host->setAppWindowAlwaysOnTop (! AppConfig::get().mainWindowOnTop);
                break;

            case 30: case 33: safe->openDeviceBrowser(); break;
            case 31: safe->setTab (settings); safe->settingsView->openSection (0); break;
            case 32: safe->setTab (settings); safe->settingsView->openSection (1); break;
            case 34:
            {
                juce::Component::SafePointer<MainComponent> inner (safe);
                safe->engine.scanPlugins ([inner]
                {
                    juce::MessageManager::callAsync ([inner]
                    {
                        if (inner != nullptr)
                            inner->refreshAll();
                    });
                });
                break;
            }

            case 41: safe->engine.getAppDir().startAsProcess(); break;
            case 42: case 53: logFolder().createDirectory(); logFolder().startAsProcess(); break;

            case 50: safe->showWelcome(); break;
            case 51: safe->setTab (settings); safe->settingsView->openSection (7); break;
            case 52: safe->setTab (settings); safe->settingsView->openSection (8); break;

            default: break;
        }
    });
}

bool MainComponent::openSessionFile (const juce::File& file, bool showErrors)
{
    if (! file.existsAsFile())
        return false;

    pluginWindows.clear();

    juce::String error;

    if (! engine.loadSession (file, error))
    {
        juce::Logger::writeToLog ("[surface] load failed for " + file.getFullPathName() + ": " + error);

        if (showErrors)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Load failed", error);

        return false;
    }

    sessionFile = file;
    AppConfig::get().lastSessionFile = file.getFullPathName();
    AppConfig::get().save();
    settingsView->setSessionFile (file);
    header.setRigTitle (file.getFileNameWithoutExtension());
    juce::Logger::writeToLog ("[surface] opened " + file.getFullPathName());

    if (visualView != nullptr)
        visualView->refresh();

    sessionModified = false;
    engine.clearUnsavedSessionChanges();
    refreshAll();

    const auto warnings = engine.getLastLoadWarnings();

    if (warnings.isNotEmpty() && showErrors)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                "Some devices are missing",
                                                "These devices could not be loaded:\n\n" + warnings);

    return true;
}

void MainComponent::saveSession (bool saveAs, std::function<void (bool)> onComplete)
{
    juce::Component::SafePointer<MainComponent> safe (this);
    auto completeSave = [safe, onComplete] (const juce::File& file)
    {
        if (safe == nullptr)
            return;

        if (! safe->engine.saveSession (file))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                    "Save failed",
                                                    "Surface could not save the session to:\n"
                                                        + file.getFullPathName());
            if (onComplete)
                onComplete (false);
            return;
        }

        safe->sessionFile = file;
        safe->sessionModified = false;
        safe->engine.clearUnsavedSessionChanges();
        AppConfig::get().lastSessionFile = file.getFullPathName();
        AppConfig::get().save();
        safe->settingsView->setSessionFile (file);
        safe->header.setRigTitle (file.getFileNameWithoutExtension());
        juce::Logger::writeToLog ("[surface] saved session to " + file.getFullPathName());
        if (onComplete)
            onComplete (true);
    };

    if (! saveAs && sessionFile != juce::File() && sessionFile.existsAsFile())
    {
        completeSave (sessionFile);
        return;
    }

    const auto startFile = sessionFile != juce::File()
                               ? sessionFile
                               : engine.getAppDir().getChildFile ("Session.srf");

    auto chooser = std::make_shared<juce::FileChooser> ("Save session", startFile, "*.srf");

    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe, chooser, completeSave, onComplete] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;

                              auto file = fc.getResult();

                              if (file == juce::File())
                              {
                                  if (onComplete)
                                      onComplete (false);
                                  return;
                              }

                              if (! file.hasFileExtension ("srf"))
                                  file = file.withFileExtension ("srf");

                              completeSave (file);
                          });
}

void MainComponent::loadSession()
{
    auto chooser = std::make_shared<juce::FileChooser> ("Open session", engine.getAppDir(),
                                                        "*.srf;*.surface;*.ivory");

    juce::Component::SafePointer<MainComponent> safe (this);

    chooser->launchAsync (juce::FileBrowserComponent::openMode
                              | juce::FileBrowserComponent::canSelectFiles,
                          [safe, chooser] (const juce::FileChooser& fc)
                          {
                              if (safe == nullptr)
                                  return;

                              const auto file = fc.getResult();

                              if (file == juce::File())
                                  return;

                              safe->confirmUnsavedChanges ([safe, file] (bool proceed)
                              {
                                  if (safe != nullptr && proceed)
                                      safe->openSessionFile (file, true);
                              });
                          });
}

void MainComponent::confirmUnsavedChanges (std::function<void (bool)> onResult)
{
    if (! sessionModified && ! engine.hasUnsavedSessionChanges())
    {
        onResult (true);
        return;
    }

    if (quitPromptOpen)
        return;

    quitPromptOpen = true;
    juce::Component::SafePointer<MainComponent> safe (this);
    const auto options = juce::MessageBoxOptions()
                             .withIconType (juce::MessageBoxIconType::WarningIcon)
                             .withTitle ("Unsaved session")
                             .withMessage ("Save your changes before continuing?")
                             .withButton ("Save")
                             .withButton ("Discard")
                             .withButton ("Cancel")
                             .withAssociatedComponent (this);
    juce::AlertWindow::showAsync (options,
        [safe, onResult] (int result)
        {
            if (safe == nullptr)
                return;

            safe->quitPromptOpen = false;
            if (result == 1)
            {
                safe->saveSession (false, [safe, onResult] (bool saved)
                {
                    if (safe != nullptr)
                        onResult (saved);
                });
            }
            else
                onResult (result == 2);
        });
}

void MainComponent::requestQuit()
{
    confirmUnsavedChanges ([] (bool proceed)
    {
        if (proceed)
            if (auto* app = juce::JUCEApplication::getInstance())
                app->quit();
    });
}

void MainComponent::startNewSession()
{
    pluginWindows.clear();
    engine.newSession();
    sessionFile = juce::File();
    settingsView->setSessionFile (sessionFile);
    visualView->resetWidgets();
    sessionModified = false;
    engine.clearUnsavedSessionChanges();
    header.setRigTitle ("Untitled");
    refreshAll();
    setTab (visual);
}

void MainComponent::newSession()
{
    juce::Component::SafePointer<MainComponent> safe (this);
    confirmUnsavedChanges ([safe] (bool proceed)
    {
        if (safe != nullptr && proceed)
            safe->startNewSession();
    });
}

void MainComponent::timerCallback()
{
    engine.checkDeviceRate();
    engine.pumpMidiEvents();
    engine.writeAutosaveIfDirty();

    const bool perfMode = AppConfig::get().performanceMode;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const double midiDeviceRefreshInterval = perfMode ? 4000.0 : 1000.0;

    if (now - lastMidiDeviceRefreshMs >= midiDeviceRefreshInterval)
    {
        lastMidiDeviceRefreshMs = now;
        juce::StringArray devices;
        juce::StringArray identifiers;
        juce::Array<bool> inputs;
        juce::Array<bool> active;
        auto& midiDeviceManager = engine.deviceManager();

        for (const auto& device : juce::MidiInput::getAvailableDevices())
        {
            devices.add ("IN   " + device.name);
            identifiers.add (device.identifier);
            inputs.add (true);
            active.add (midiDeviceManager.isMidiInputDeviceEnabled (device.identifier));
        }

        for (const auto& device : juce::MidiOutput::getAvailableDevices())
        {
            devices.add ("OUT  " + device.name);
            identifiers.add (device.identifier);
            inputs.add (false);
            active.add (engine.isMidiOutputDeviceActive (device.identifier));
        }

        auto deviceList = devices.joinIntoString ("\n");
        for (int i = 0; i < identifiers.size(); ++i)
            deviceList += "\n" + identifiers[i] + (active[i] ? " 1" : " 0");

        if (deviceList != cachedMidiDeviceList)
        {
            cachedMidiDeviceList = deviceList;
            cachedMidiDeviceIds = identifiers;
            cachedMidiDeviceNames = devices;
            cachedMidiDeviceInputs = inputs;
            sidebar.setMidiDevices (devices, identifiers, inputs, active);
        }
    }

    const bool midiActive = (juce::Time::getMillisecondCounterHiRes() - engine.getLastMidiActivityMs()) < 800.0;
    const bool phoneConnected = link != nullptr && link->hasClient();
    sidebar.setPhoneConnected (phoneConnected);
    const juce::String right = juce::String ("MIDI  " + kDot + "  Clock: ")
                                   + (engine.isClockExternal() ? "external" : "internal")
                                   + "  " + kDot + "  Phone: "
                                   + (phoneConnected ? "connected" : "offline");

    juce::String hoverHint;
    if (AppConfig::get().showHoverHints)
    {
        auto* hovered = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        while (hovered != nullptr && hoverHint.isEmpty())
        {
            if (auto* client = dynamic_cast<juce::TooltipClient*> (hovered))
                hoverHint = client->getTooltip();

            hovered = hovered->getParentComponent();
        }
    }

    if (cachedAudioStatus.isEmpty() || now - lastAudioStatusRefreshMs >= 500.0)
    {
        cachedAudioStatus = engine.getStatusBarText();
        lastAudioStatusRefreshMs = now;
    }

    statusBar.setState (cachedAudioStatus, right, midiActive, hoverHint);

    // value sync for the phone (TCP only; USB CC is not available out of Windows)
    if (link != nullptr && link->hasClient() && visualView != nullptr)
        for (const auto& value : visualView->buildAndroidValues())
            if (link->send (value.line))
                visualView->markAndroidValueSent (value.id, value.value);

    // performance / transpose / metronome / note monitor feedback to the phone dock
    const bool linkHasClient = link != nullptr && link->hasClient();

    if (linkHasClient && ! lastLinkClient)
    {
        // a new phone connection starts with clean sentinels so the full live state is sent once
        lastLinkMod = -1;
        lastLinkPitch = -1;
        lastLinkExpression = -1;
        lastLinkTranspose = -999;
        lastLinkMetroOn = ! engine.isMetronomeOn();
        lastLinkMetroBpm = -1.0;
        lastLinkMetroStyle = juce::String::fromUTF8 ("\x01");
        lastLinkClickVolume = -1.0;
        lastLinkPatternVolume = -1.0;
        lastLinkPatternEnabled = ! engine.isPatternEnabled();
        lastLinkRhythmState.clear();
        lastLinkRhythmLibraryRev = -1;
        lastLinkNotes.reset();
    }

    lastLinkClient = linkHasClient;

    if (linkHasClient)
    {
        const int mod = juce::jmax (0, engine.getLastModWheel());
        const int pitch = engine.getLastPitchBend();
        const int expression = juce::jmax (0, engine.getLastExpression());

        if (mod != lastLinkMod || pitch != lastLinkPitch || expression != lastLinkExpression)
        {
            if (link->sendPerf (mod, pitch, expression))
            {
                lastLinkMod = mod;
                lastLinkPitch = pitch;
                lastLinkExpression = expression;
            }
        }

        const int transpose = engine.getMidiTranspose();
        if (transpose != lastLinkTranspose)
        {
            if (link->sendTransposeToPhone (transpose))
                lastLinkTranspose = transpose;
        }

        const bool metroOn = engine.isMetronomeOn();
        const double metroBpm = engine.getBpm();
        const auto metroStyle = engine.getMetronomeStyle();
        const double clickVol = (double) engine.getClickVolume();
        const double patternVol = (double) engine.getPatternVolume();
        const bool patternOn = engine.isPatternEnabled();

        if (metroOn != lastLinkMetroOn
            || std::abs (metroBpm - lastLinkMetroBpm) > 0.05
            || metroStyle != lastLinkMetroStyle
            || std::abs (clickVol - lastLinkClickVolume) > 0.005
            || std::abs (patternVol - lastLinkPatternVolume) > 0.005
            || patternOn != lastLinkPatternEnabled)
        {
            if (link->sendMetronomeToPhone (metroOn, metroBpm, metroStyle, clickVol, patternVol, patternOn))
            {
                lastLinkMetroOn = metroOn;
                lastLinkMetroBpm = metroBpm;
                lastLinkMetroStyle = metroStyle;
                lastLinkClickVolume = clickVol;
                lastLinkPatternVolume = patternVol;
                lastLinkPatternEnabled = patternOn;
            }
        }

        const auto notes = engine.getActiveMidiInputNotes();
        const auto changed = notes ^ lastLinkNotes;
        if (changed.any())
        {
            for (int note = 0; note < 128; ++note)
                if (changed.test ((size_t) note))
                    link->sendNoteMonitor (notes.test ((size_t) note), note, notes.test ((size_t) note) ? 110 : 0);
            lastLinkNotes = notes;
        }
    }

    // Rhythm state and style library for the phone's Rhythm panel. The cached
    // strings are also used for the welcome burst right after pairing.
    // Performance Mode only refreshes those caches when a phone is connected
    // or once every four ticks when idle.
    const bool refreshRhythmCache = ! perfMode || linkHasClient
                                    || ((++performanceTimerTick % 4) == 0);

    if (rhythmView != nullptr && refreshRhythmCache)
    {
        const auto rhythmLine = rhythmView->buildLinkStateJson();
        const int libraryRev = rhythmView->getLibraryRevision();
        juce::String libraryLine;

        {
            const juce::ScopedLock cacheLock (androidCacheLock);
            androidRhythmStateCache = rhythmLine;

            if (libraryRev != cachedRhythmLibraryRev || androidRhythmLibraryCache.isEmpty())
            {
                androidRhythmLibraryCache = rhythmView->buildLinkLibraryJson();
                cachedRhythmLibraryRev = libraryRev;
            }

            libraryLine = androidRhythmLibraryCache;
        }

        if (linkHasClient)
        {
            if (rhythmLine != lastLinkRhythmState && link->send (rhythmLine))
                lastLinkRhythmState = rhythmLine;

            if (libraryRev != lastLinkRhythmLibraryRev && link->send (libraryLine))
                lastLinkRhythmLibraryRev = libraryRev;
        }
    }

    // keep the cached layout's v fields current for the next pairing
    if (link != nullptr && link->hasClient())
    {
        if (! perfMode || link->getRevision() != lastSentRevision)
            refreshAndroidLayout();

        flushAndroidLayout();
    }

    // the settings view shows a live MIDI monitor and CC map list
    if (currentTab == settings)
        settingsView->refresh();
}

} // namespace surface
