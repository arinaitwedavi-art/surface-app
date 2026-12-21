#include "UI.h"
#include "Engine.h"
#include "Rhythm.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace surface
{
namespace
{
void styleRhythmButton (juce::TextButton& button, bool active, bool danger = false)
{
    const auto bg = active ? (danger ? SCol::danger.withAlpha (0.18f) : SCol::primary.withAlpha (0.16f))
                           : SCol::bg;
    const auto fg = active ? (danger ? SCol::danger : SCol::primary) : SCol::text;
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
}

bool isStyleExtension (const juce::String& ext)
{
    return ext.equalsIgnoreCase (".prs") || ext.equalsIgnoreCase (".sty")
           || ext.equalsIgnoreCase (".sst") || ext.equalsIgnoreCase (".bcs");
}

void copyStylesRecursively (const juce::File& source, const juce::File& destination)
{
    if (! source.isDirectory())
        return;

    juce::Array<juce::File> files;
    source.findChildFiles (files, juce::File::findFiles, true, "*");

    for (const auto& file : files)
    {
        if (! isStyleExtension (file.getFileExtension()))
            continue;

        const auto relative = file.getRelativePathFrom (source);
        auto target = destination.getChildFile (relative);
        target.getParentDirectory().createDirectory();

        if (! target.existsAsFile() || target.getLastModificationTime() < file.getLastModificationTime())
            file.copyFileTo (target);
    }
}

double rhythmFineAlpha (int mode, double dtMs) noexcept
{
    static const double tauMs[6] { 0.0, 45.0, 135.0, 380.0, 950.0, 2400.0 };
    const int m = juce::jlimit (0, 5, mode);
    if (m == 0)
        return 1.0;

    return 1.0 - std::exp (-juce::jlimit (4.0, 100.0, dtMs) / tauMs[m]);
}

void drawCardShadow (juce::Graphics& g, juce::Rectangle<float> bounds, float radius)
{
    for (int layer = 4; layer > 0; --layer)
    {
        g.setColour (juce::Colours::black.withAlpha (0.008f * (float) layer));
        g.fillRoundedRectangle (bounds.translated (0.0f, (float) layer * 0.7f),
                                radius + (float) layer * 0.5f);
    }
}
} // namespace

RhythmView::RhythmView (Engine& e)
    : engine (e)
{
    setOpaque (true);
    setWantsKeyboardFocus (false);

    partLevels.fill (0.75f);
    partTargets.fill (0.75f);
    partSlewing.fill (false);
    introSectionIndex.fill (-1);
    mainSectionIndex.fill (-1);
    endingSectionIndex.fill (-1);
    levelsOpen = AppConfig::get().rhythmFadersOpen;
    metronomeArmed = engine.isMetronomeOn();
    lastEngineMetronomeOn = metronomeArmed;
    lastMetronome = metronomeArmed;
    lastPlaying = engine.isRhythmPlaying();
    lastBpm = juce::roundToInt (engine.getBpm());
    lastCurrentSection = engine.getRhythmCurrentSection();

    for (int i = 0; i < numRhythmParts; ++i)
        engine.setRhythmPartGain (i, gainForLevel (partLevels[(size_t) i]));

    styleBox.setTooltip ("Choose a Yamaha .prs style from the Surface rhythm library");
    styleBox.onChange = [this]
    {
        if (updatingControls)
            return;
        loadSelectedStyle();
    };
    styleBox.setColour (juce::ComboBox::backgroundColourId, SCol::bg);
    styleBox.setColour (juce::ComboBox::textColourId, SCol::text);
    styleBox.setColour (juce::ComboBox::outlineColourId, SCol::line);
    styleBox.setColour (juce::ComboBox::arrowColourId, SCol::muted);
    addAndMakeVisible (styleBox);

    refreshStyles.onClick = [this]
    {
        scanStyles();
        loadSelectedStyle();
        repaint();
    };
    addAndMakeVisible (refreshStyles);

    addFolderButton.onClick = [this]
    {
        folderChooser = std::make_unique<juce::FileChooser> (
            "Choose a folder of Yamaha style files (.prs)", juce::File(), "*");
        juce::Component::SafePointer<RhythmView> safe (this);
        folderChooser->launchAsync (juce::FileBrowserComponent::openMode
                                        | juce::FileBrowserComponent::canSelectDirectories,
                                    [safe] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;

            const auto folder = chooser.getResult();
            if (! folder.isDirectory())
                return;

            const auto dest = safe->engine.getAppDir().getChildFile ("rhythms")
                                                             .getChildFile ("Imported")
                                                             .getChildFile (folder.getFileName());
            copyStylesRecursively (folder, dest);
            safe->scanStyles();

            int chosen = -1;
            for (int i = 0; i < (int) safe->styleFiles.size(); ++i)
                if (safe->styleFiles[(size_t) i].isAChildOf (dest))
                {
                    chosen = i;
                    break;
                }

            if (chosen >= 0)
            {
                safe->styleBox.setSelectedItemIndex (chosen, juce::dontSendNotification);
                safe->loadSelectedStyle();
            }
            else if (! safe->styleFiles.empty())
            {
                safe->loadSelectedStyle();
            }
            safe->repaint();
        });
    };
    addAndMakeVisible (addFolderButton);

    playButton.setTooltip ("Start or stop the rhythm and shared tempo");
    playButton.onClick = [this]
    {
        const bool start = ! engine.isRhythmPlaying();

        juce::Logger::writeToLog (juce::String ("[surface] rhythm transport: ") + (start ? "play" : "stop")
                                  + " bpm=" + juce::String (juce::roundToInt (engine.getBpm())));

        if (start)
        {
            if (engine.getRhythmStyle() == nullptr)
            {
                if (! stylesScanned)
                    scanStyles();
                loadSelectedStyle();
            }

            engine.setRhythmPlaying (true);
            engine.setMetronomeOn (metronomeArmed);
            lastEngineMetronomeOn = engine.isMetronomeOn();
        }
        else
        {
            engine.setRhythmPlaying (false);
            engine.setMetronomeOn (false);
            lastEngineMetronomeOn = false;
        }

        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (playButton);

    bpmDown.setTooltip ("Decrease tempo");
    bpmDown.onClick = [this]
    {
        engine.setBpm (juce::jlimit (30.0, 300.0, std::round (engine.getBpm()) - 1.0));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (bpmDown);

    bpmUp.setTooltip ("Increase tempo");
    bpmUp.onClick = [this]
    {
        engine.setBpm (juce::jlimit (30.0, 300.0, std::round (engine.getBpm()) + 1.0));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (bpmUp);

    metronomeToggle.setTooltip ("Metronome on or off for this tempo");
    metronomeToggle.onClick = [this]
    {
        metronomeArmed = ! metronomeArmed;
        engine.setMetronomeOn (metronomeArmed);
        lastEngineMetronomeOn = engine.isMetronomeOn();
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (metronomeToggle);

    metroStyleBox.setTooltip ("Metronome style");
    metroStyleBox.onChange = [this]
    {
        if (updatingControls)
            return;

        const auto names = engine.getMetronomeStyles();
        const int idx = metroStyleBox.getSelectedId() - 1;

        if (juce::isPositiveAndBelow (idx, names.size()))
            engine.setMetronomeStyle (names[idx]);
    };
    metroStyleBox.setColour (juce::ComboBox::backgroundColourId, SCol::bg);
    metroStyleBox.setColour (juce::ComboBox::textColourId, SCol::text);
    metroStyleBox.setColour (juce::ComboBox::outlineColourId, SCol::line);
    metroStyleBox.setColour (juce::ComboBox::arrowColourId, SCol::muted);
    addAndMakeVisible (metroStyleBox);

    auto setupPreset = [this] (juce::TextButton& b, int preset)
    {
        b.onClick = [this, preset] { setPreset (preset); };
        addAndMakeVisible (b);
    };
    setupPreset (presetDrums, 0);
    setupPreset (presetDrumsBass, 1);
    setupPreset (presetFull, 2);
    presetDrums.setTooltip ("Only drums and percussion");
    presetDrumsBass.setTooltip ("Drums, percussion and bass");
    presetFull.setTooltip ("All style parts");

    levelsToggle.setTooltip ("Show or hide the part volume faders");
    levelsToggle.onClick = [this]
    {
        levelsOpen = ! levelsOpen;
        AppConfig::get().rhythmFadersOpen = levelsOpen;
        AppConfig::get().save();
        resized();
        updatePartButtons();
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (levelsToggle);

    auto setupSectionButton = [this] (juce::TextButton& b, RhythmSectionRole role, int letter)
    {
        b.onClick = [this, role, letter]
        {
            if (auto* style = engine.getRhythmStyle())
            {
                const int idx = style->findSection (role, letter);
                if (idx >= 0)
                {
                    engine.requestRhythmSection (idx, false);
                    selectionTimeMs = juce::Time::getMillisecondCounterHiRes();
                    updateTransportControls();
                    repaint();
                }
            }
        };
    };

    for (int i = 0; i < 4; ++i)
    {
        const auto suffix = juce::String::charToString ((juce::juce_wchar) ('A' + i));
        auto* ib = introButtons.add (new juce::TextButton ("Intro " + suffix));
        auto* mb = mainButtons.add (new juce::TextButton ("Main " + suffix));
        auto* eb = endingButtons.add (new juce::TextButton ("Ending " + suffix));
        setupSectionButton (*ib, RhythmSectionRole::intro, i);
        setupSectionButton (*mb, RhythmSectionRole::main, i);
        setupSectionButton (*eb, RhythmSectionRole::ending, i);
        addAndMakeVisible (ib);
        addAndMakeVisible (mb);
        addAndMakeVisible (eb);
    }

    fillButton.setTooltip ("Play a fill, then return to the current main");
    fillButton.onClick = [this]
    {
        auto* style = engine.getRhythmStyle();
        if (style == nullptr)
            return;

        int mainLetter = 0;
        const int cur = engine.getRhythmCurrentSection();

        if (juce::isPositiveAndBelow (cur, (int) style->sections.size())
            && style->sections[(size_t) cur].role == RhythmSectionRole::main)
            mainLetter = style->sections[(size_t) cur].letter;

        const int fill = style->findFirstFill (mainLetter);
        if (fill >= 0)
        {
            engine.requestRhythmSection (fill, true);
            selectionTimeMs = juce::Time::getMillisecondCounterHiRes();
            updateTransportControls();
            repaint();
        }
    };
    addAndMakeVisible (fillButton);

    for (int i = 0; i < numRhythmParts; ++i)
    {
        auto* b = partButtons.add (new juce::TextButton (rhythmPartName (i)));
        b->onClick = [this, i]
        {
            engine.setRhythmPartEnabled (i, ! engine.isRhythmPartEnabled (i));
            currentPreset = -1;
            updatePartButtons();
            updateTransportControls();
            repaint();
        };
        addChildComponent (b);
    }

    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
    startTimerHz (30);
}

RhythmView::~RhythmView()
{
    stopTimer();
}

void RhythmView::ensureRhythmLibrary()
{
    auto ownDir = engine.getAppDir().getChildFile ("rhythms");
    ownDir.createDirectory();

    juce::Array<juce::File> existing;
    ownDir.findChildFiles (existing, juce::File::findFiles, true, "*");
    bool hasStyle = false;

    for (const auto& f : existing)
        if (isStyleExtension (f.getFileExtension()))
        {
            hasStyle = true;
            break;
        }

    if (hasStyle)
        return;

    // One-time migration from a standard JJazzLab user folder. Surface keeps
    // its own copy and never touches JJazzLab again after this.
    const auto legacy = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                            .getChildFile ("JJazzLab")
                            .getChildFile ("Rhythms");

    if (legacy.isDirectory())
        copyStylesRecursively (legacy, ownDir);
}

void RhythmView::scanStyles()
{
    stylesScanned = true;
    ensureRhythmLibrary();

    styleFiles.clear();
    const auto dir = engine.getAppDir().getChildFile ("rhythms");
    juce::Array<juce::File> all;
    dir.findChildFiles (all, juce::File::findFiles, true, "*");

    for (const auto& f : all)
        if (isStyleExtension (f.getFileExtension()))
            styleFiles.push_back (f);

    std::sort (styleFiles.begin(), styleFiles.end(), [&dir] (const juce::File& a, const juce::File& b)
    {
        return a.getRelativePathFrom (dir).compareIgnoreCase (b.getRelativePathFrom (dir)) < 0;
    });

    juce::Logger::writeToLog ("[surface] rhythm library: " + juce::String ((int) styleFiles.size())
                              + " styles in " + dir.getFullPathName());

    if (juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_SCAN_ALL", {}) == "1")
    {
        int okCount = 0, failCount = 0;
        for (const auto& f : styleFiles)
        {
            std::shared_ptr<RhythmStyleData> testStyle;
            juce::String testError;
            if (RhythmStyleLoader::load (f, testStyle, testError))
                ++okCount;
            else
            {
                ++failCount;
                if (failCount <= 10)
                    juce::Logger::writeToLog ("[surface] rhythm parse failed: " + f.getFullPathName()
                                              + " - " + testError);
            }
        }
        juce::Logger::writeToLog ("[surface] rhythm parse all: ok=" + juce::String (okCount)
                                  + " failed=" + juce::String (failCount));
    }

    const auto previousPath = AppConfig::get().rhythmStylePath;
    updatingControls = true;
    styleBox.clear (juce::dontSendNotification);

    int selected = -1;

    for (int i = 0; i < (int) styleFiles.size(); ++i)
    {
        const auto rel = styleFiles[(size_t) i].getRelativePathFrom (dir).replaceCharacter ('\\', '/');
        const auto label = rel.upToLastOccurrenceOf (".", false, false);
        styleBox.addItem (label, i + 1);

        if (selected < 0 && styleFiles[(size_t) i].getFullPathName() == previousPath)
            selected = i;
    }

    if (selected < 0 && ! styleFiles.empty())
        selected = 0;

    if (selected >= 0)
        styleBox.setSelectedItemIndex (selected, juce::dontSendNotification);
    else
        styleBox.setTextWhenNothingSelected ("No styles - use Import folder...");

    updatingControls = false;
    rebuildSectionButtons();
    updateTransportControls();
    repaint();
}

void RhythmView::loadSelectedStyle()
{
    const int idx = styleBox.getSelectedItemIndex();

    if (! juce::isPositiveAndBelow (idx, (int) styleFiles.size()))
    {
        engine.clearRhythmStyle();
        rebuildSectionButtons();
        updateTransportControls();
        repaint();
        return;
    }

    std::shared_ptr<RhythmStyleData> style;
    juce::String error;

    if (! RhythmStyleLoader::load (styleFiles[(size_t) idx], style, error))
    {
        juce::Logger::writeToLog ("[surface] rhythm style load failed: "
                                  + styleFiles[(size_t) idx].getFullPathName() + " - " + error);
        engine.clearRhythmStyle();
        rebuildSectionButtons();
        updateTransportControls();
        repaint();
        return;
    }

    engine.setRhythmStyle (style);
    const int mainIndex = style->findSection (RhythmSectionRole::main, 0);

    if (mainIndex >= 0)
        engine.requestRhythmSection (mainIndex, false);

    juce::Logger::writeToLog ("[surface] rhythm style loaded: " + style->name
                              + " ppq=" + juce::String (style->ppq)
                              + " " + juce::String (style->timeSigNum) + "/" + juce::String (style->timeSigDen)
                              + " sections=" + juce::String ((int) style->sections.size()));

    AppConfig::get().rhythmStylePath = styleFiles[(size_t) idx].getFullPathName();
    AppConfig::get().save();

    lastStyleName = styleFiles[(size_t) idx].getFileNameWithoutExtension();
    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
    repaint();
}

void RhythmView::rebuildSectionButtons()
{
    introSectionIndex.fill (-1);
    mainSectionIndex.fill (-1);
    endingSectionIndex.fill (-1);
    fillSectionIndex = -1;

    auto* style = engine.getRhythmStyle();

    auto enableButton = [style] (juce::TextButton* b, int sectionIdx)
    {
        if (b == nullptr)
            return;

        bool ok = false;

        if (style != nullptr && juce::isPositiveAndBelow (sectionIdx, (int) style->sections.size()))
            ok = ! style->sections[(size_t) sectionIdx].notes.empty();

        b->setEnabled (ok);
    };

    if (style != nullptr)
    {
        for (int i = 0; i < 4; ++i)
        {
            introSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::intro, i);
            mainSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::main, i);
            endingSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::ending, i);
            enableButton (introButtons[i], introSectionIndex[(size_t) i]);
            enableButton (mainButtons[i], mainSectionIndex[(size_t) i]);
            enableButton (endingButtons[i], endingSectionIndex[(size_t) i]);
        }

        for (int i = 0; i < (int) style->sections.size(); ++i)
            if (style->sections[(size_t) i].role == RhythmSectionRole::fill
                && ! style->sections[(size_t) i].notes.empty())
            {
                fillSectionIndex = i;
                break;
            }

        fillButton.setEnabled (fillSectionIndex >= 0);
    }
    else
    {
        for (int i = 0; i < 4; ++i)
        {
            if (auto* b = introButtons[i]) b->setEnabled (false);
            if (auto* b = mainButtons[i]) b->setEnabled (false);
            if (auto* b = endingButtons[i]) b->setEnabled (false);
        }

        fillButton.setEnabled (false);
    }
}

float RhythmView::gainForLevel (float level) const noexcept
{
    level = juce::jlimit (0.0f, 1.0f, level);

    if (level <= 0.75f)
        return level / 0.75f;

    return 1.0f + ((level - 0.75f) / 0.25f) * 0.8f;
}

void RhythmView::setPartLevel (int part, float newLevel, bool fromMouse)
{
    if (! juce::isPositiveAndBelow (part, numRhythmParts))
        return;

    newLevel = juce::jlimit (0.0f, 1.0f, newLevel);
    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);

    if (fromMouse && fineMode > 0)
    {
        partTargets[(size_t) part] = newLevel;
        partSlewing[(size_t) part] = std::abs (partLevels[(size_t) part] - newLevel) > 0.0005f;
        lastFineMs = 0.0;
    }
    else
    {
        partLevels[(size_t) part] = newLevel;
        partTargets[(size_t) part] = newLevel;
        partSlewing[(size_t) part] = false;
        engine.setRhythmPartGain (part, gainForLevel (newLevel));
    }
}

void RhythmView::setPreset (int preset)
{
    currentPreset = juce::jlimit (0, 2, preset);

    for (int part = 0; part < numRhythmParts; ++part)
    {
        bool on = false;

        if (currentPreset == 0)
            on = part == partDrums || part == partPercussion;
        else if (currentPreset == 1)
            on = part == partDrums || part == partPercussion || part == partBass;
        else
            on = true;

        engine.setRhythmPartEnabled (part, on);
    }

    updatePartButtons();
    updateTransportControls();
    repaint();
}

void RhythmView::updatePartButtons()
{
    auto* style = engine.getRhythmStyle();
    const bool styleHasPart = style != nullptr;

    for (int part = 0; part < numRhythmParts; ++part)
    {
        auto* b = partButtons[part];
        if (b == nullptr)
            continue;

        const bool on = engine.isRhythmPartEnabled (part);
        const bool hasNotes = ! styleHasPart || style->hasPart (part);
        b->setVisible (levelsOpen);
        b->setEnabled (levelsOpen);
        b->setAlpha (hasNotes ? 1.0f : 0.55f);
        styleRhythmButton (*b, on);
        b->setColour (juce::TextButton::textColourOffId, on ? SCol::primary : SCol::muted);
    }
}

juce::Rectangle<int> RhythmView::fadersContentArea() const
{
    const int W = getWidth();
    const int H = getHeight();
    const bool compact = W < 800;
    const int cardW = juce::jmax (100, W - 32);
    const int left = 16 + 24;
    const int presetY = 22 + 44 + (compact ? 78 : 42);
    const int sectionsTop = presetY + 42;
    const int sectionsBottom = sectionsTop + 3 * 38;
    return { left + 8, sectionsBottom + 12, juce::jmax (120, cardW - 56),
             juce::jmax (90, H - sectionsBottom - 44) };
}

int RhythmView::partAtPoint (juce::Point<int> point) const
{
    if (! levelsOpen)
        return -1;

    for (int i = 0; i < numRhythmParts; ++i)
        if (partTanks[(size_t) i].contains (point))
            return i;

    return -1;
}

void RhythmView::resized()
{
    const int W = getWidth();
    const int cardX = 16;
    const int cardW = juce::jmax (100, W - 32);
    const int left = cardX + 24;
    const int right = cardX + cardW - 24;
    const bool compact = W < 800;

    const int styleY = 22;
    const int topRightW = 96 + 8 + 128;
    const int styleX = left + 132;
    styleBox.setBounds (styleX, styleY, juce::jmax (100, right - styleX - topRightW - 8), 28);
    refreshStyles.setBounds (right - topRightW, styleY, 96, 28);
    addFolderButton.setBounds (right - 128, styleY, 128, 28);

    const int tempoY = styleY + 44;
    int x = left;
    playButton.setBounds (x, tempoY, 92, 34);
    x += 100;
    bpmDown.setBounds (x, tempoY, 34, 34);
    x += 40;
    x += 78;
    bpmUp.setBounds (x, tempoY, 34, 34);
    x += 42;
    metronomeToggle.setBounds (x, tempoY, 146, 34);
    x += 154;

    if (! compact)
    {
        metroStyleBox.setBounds (x, tempoY, juce::jmax (110, right - x), 34);
    }
    else
    {
        metroStyleBox.setBounds (left + 130, tempoY + 40, juce::jmax (110, right - left - 130), 30);
    }

    const int presetY = compact ? tempoY + 78 : tempoY + 42;
    {
        const int levelsW = 106;
        const int avail = juce::jmax (240, right - left - levelsW - 12);
        const int pw = juce::jmax (88, (avail - 12) / 3);
        presetDrums.setBounds (left, presetY, pw, 32);
        presetDrumsBass.setBounds (left + pw + 6, presetY, pw, 32);
        presetFull.setBounds (left + (pw + 6) * 2, presetY,
                              juce::jmax (100, right - left - levelsW - 12 - (pw + 6) * 2), 32);
        levelsToggle.setBounds (right - levelsW, presetY, levelsW, 32);
    }

    const int sectionsTop = presetY + 42;
    const int labelW = compact ? 54 : 68;
    const int btnGap = 6;
    const int sectionButtonH = 30;

    auto placeFour = [&] (juce::OwnedArray<juce::TextButton>& buttons, int row)
    {
        const int startX = left + labelW;
        const int available = juce::jmax (120, right - startX);
        const int bw = juce::jmax (42, (available - btnGap * 3) / 4);

        for (int i = 0; i < 4 && i < buttons.size(); ++i)
            buttons[i]->setBounds (startX + i * (bw + btnGap), row,
                                   i == 3 ? available - 3 * (bw + btnGap) : bw, sectionButtonH);
    };

    placeFour (introButtons, sectionsTop);
    placeFour (mainButtons, sectionsTop + 38);
    placeFour (endingButtons, sectionsTop + 76);

    {
        const int startX = left + labelW;
        const int available = juce::jmax (120, right - startX);
        const int bw = juce::jmax (42, (available - btnGap * 3) / 4);
        const int fillX = startX + 4 * (bw + btnGap);

        if (fillX + 64 <= right + 4)
            fillButton.setBounds (fillX, sectionsTop + 38, juce::jmin (86, right - fillX), sectionButtonH);
        else
            fillButton.setBounds (right - 72, sectionsTop + 38, 72, sectionButtonH);
    }

    const auto faderArea = fadersContentArea();

    if (levelsOpen)
    {
        const int colW = juce::jmax (40, faderArea.getWidth() / numRhythmParts);
        const int btnH = 28;

        for (int i = 0; i < numRhythmParts; ++i)
        {
            const int colX = faderArea.getX() + i * colW;
            const int centerX = colX + colW / 2;
            const int tankW = juce::jlimit (30, 68, colW - 18);
            const int btnW = juce::jlimit (44, 96, colW - 6);
            const auto tank = juce::Rectangle<int> (centerX - tankW / 2, faderArea.getY() + 18,
                                                    tankW, juce::jmax (54, faderArea.getHeight() - btnH - 26));
            partTanks[(size_t) i] = tank;

            if (auto* b = partButtons[i])
            {
                b->setBounds (centerX - btnW / 2, tank.getBottom() + 6, btnW, btnH);
                b->setVisible (true);
            }
        }
    }
    else
    {
        for (int i = 0; i < numRhythmParts; ++i)
        {
            partTanks[(size_t) i] = {};
            if (auto* b = partButtons[i])
                b->setVisible (false);
        }
    }
}

void RhythmView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    const int W = getWidth();
    const int H = getHeight();
    const bool compact = W < 800;
    const int cardX = 16;
    const int cardY = 12;
    const int cardW = juce::jmax (100, W - 32);
    const int cardH = juce::jmax (100, H - 24);
    const int left = cardX + 24;
    const int right = cardX + cardW - 24;

    drawCardShadow (g, juce::Rectangle<float> ((float) cardX, (float) cardY, (float) cardW, (float) cardH), 10.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle ((float) cardX, (float) cardY, (float) cardW, (float) cardH, 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Rhythm", left, 20, 76, 22, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (12.0f));
    g.drawText ("Style", left + 82, 22, 48, 28, juce::Justification::centredLeft);

    const int tempoY = 22 + 44;
    int x = left;
    x += 100;
    x += 40;
    g.setColour (SCol::text);
    g.setFont (uiFont (14.0f, true));
    g.drawText (juce::String ((int) std::round (engine.getBpm())) + " BPM", x, tempoY, 78, 34,
                juce::Justification::centred);

    x += 78;
    x += 34;
    x += 42;
    x += 146;

    if (! compact)
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText ("Metronome style", x + 8, tempoY - 14, 160, 14, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        g.drawText ("Metronome style", left, tempoY + 40, 126, 30, juce::Justification::centredLeft);
    }

    const int presetY = compact ? tempoY + 78 : tempoY + 42;
    const int sectionsTop = presetY + 42;

    g.setColour (SCol::muted);
    g.setFont (uiFont (10.5f, true));
    g.drawText ("INTRO", left, sectionsTop, 64, 30, juce::Justification::centredLeft);
    g.drawText ("MAIN", left, sectionsTop + 38, 64, 30, juce::Justification::centredLeft);
    g.drawText ("ENDING", left, sectionsTop + 76, 64, 30, juce::Justification::centredLeft);

    if (auto* style = engine.getRhythmStyle())
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f));
        juce::String info = juce::String (style->timeSigNum) + "/" + juce::String (style->timeSigDen)
                            + (style->sections.empty() ? ""
                                                       : "  " + juce::String ((int) style->sections.size()) + " sections");
        g.drawText (info, right - 260, sectionsTop + 76, 260, 30, juce::Justification::centredRight);
    }
    else
    {
        g.setColour (SCol::danger);
        g.setFont (uiFont (12.0f));
        g.drawText ("Choose a .prs style to start", left + 70, sectionsTop + 38, 360, 30,
                    juce::Justification::centredLeft);
    }

    if (levelsOpen)
    {
        for (int i = 0; i < numRhythmParts; ++i)
            drawPartFader (g, i);
    }
    else
    {
        const auto area = fadersContentArea();
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawText ("Levels are hidden. Tap Levels to adjust Drums, Percussion, Bass, Chords, Pad and Phrases.",
                    area.getX() + 8, area.getY() + 18, juce::jmax (100, area.getWidth() - 16), 24,
                    juce::Justification::centredLeft, true);
    }
}

void RhythmView::drawPartFader (juce::Graphics& g, int part)
{
    const auto tank = partTanks[(size_t) part];
    if (tank.isEmpty())
        return;

    static const juce::Colour partCols[numRhythmParts] {
        juce::Colour (0xff2fd8c5), juce::Colour (0xff8b7cf6), juce::Colour (0xff3bb8e8),
        juce::Colour (0xfff07178), juce::Colour (0xfff5a623), juce::Colour (0xff4ade9e),
        juce::Colour (0xffc084fc)
    };

    const auto colour = partCols[juce::jlimit (0, numRhythmParts - 1, part)];
    const float level = juce::jlimit (0.0f, 1.0f, partLevels[(size_t) part]);
    const float radius = juce::jmin (10.0f, (float) tank.getWidth() * 0.25f);
    const auto r = tank.toFloat();

    g.setColour (SCol::secondary);
    g.fillRoundedRectangle (r, radius);

    const float levelY = r.getBottom() - level * r.getHeight();

    if (level > 0.001f)
    {
        const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
        const bool glow = fineMode >= 3 && (partSlewing[(size_t) part]
                                            || std::abs (partTargets[(size_t) part] - partLevels[(size_t) part]) > 0.0015f);
        const double speed = fineMode == 3 ? 1.0 : (fineMode == 4 ? 0.55 : 0.32);
        const double phase = juce::Time::getMillisecondCounterHiRes() * 0.001 * 4.6 * speed;
        const float wave = glow ? (float) std::sin (phase) : 0.0f;
        const float crest = juce::jmin (7.0f, r.getWidth() * 0.12f) * (glow ? (1.0f + 0.35f * wave) : 1.0f);

        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, radius);
        g.reduceClipRegion (clip);

        juce::Path liquid;
        liquid.startNewSubPath (r.getX(), r.getBottom());
        liquid.lineTo (r.getRight(), r.getBottom());
        liquid.lineTo (r.getRight(), levelY);
        liquid.cubicTo (r.getRight() - r.getWidth() * 0.28f, levelY - crest,
                        r.getX() + r.getWidth() * 0.28f, levelY - crest,
                        r.getX(), levelY);
        liquid.closeSubPath();
        g.setColour (colour);
        g.fillPath (liquid);

        if (glow)
        {
            const float pulse = 0.55f + 0.45f * (float) std::sin (phase * 1.7f + 0.6f);
            g.setColour (colour.brighter (0.55f).withAlpha (0.24f + 0.32f * pulse));
            g.fillRoundedRectangle (r.getX() + 2.0f, levelY - 3.0f, r.getWidth() - 4.0f, 7.0f, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.20f + 0.24f * pulse));
            g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.24f, levelY + 2.0f,
                                    r.getWidth() * 0.22f, 2.0f, 1.0f);
        }
    }

    g.setColour (SCol::muted);
    g.setFont (uiFont (10.0f));
    g.drawText (juce::String (juce::roundToInt (level * 100.0f)) + "%",
                tank.getX(), tank.getY() - 16, tank.getWidth(), 14, juce::Justification::centred);
}

void RhythmView::mouseDown (const juce::MouseEvent& e)
{
    const int part = partAtPoint (e.getPosition());
    if (part < 0)
        return;

    draggingPart = part;
    const auto tank = partTanks[(size_t) part];
    const float level = 1.0f - (float) (e.getPosition().getY() - tank.getY()) / (float) juce::jmax (1, tank.getHeight());
    setPartLevel (part, level, true);
    repaint();
}

void RhythmView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingPart < 0)
        return;

    const auto tank = partTanks[(size_t) draggingPart];
    const float level = 1.0f - (float) (e.getPosition().getY() - tank.getY()) / (float) juce::jmax (1, tank.getHeight());
    setPartLevel (draggingPart, level, true);
    repaint();
}

void RhythmView::mouseUp (const juce::MouseEvent&)
{
    draggingPart = -1;
}

void RhythmView::refresh()
{
    if (! stylesScanned)
    {
        scanStyles();
        loadSelectedStyle();
    }

    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
    resized();
    repaint();
}

void RhythmView::updateTransportControls()
{
    const bool playing = engine.isRhythmPlaying();
    const bool metroOn = engine.isMetronomeOn();
    const int bpm = juce::roundToInt (engine.getBpm());
    const int current = engine.getRhythmCurrentSection();

    // Detect external metronome changes (phone link) without losing armed state.
    if (metroOn != lastEngineMetronomeOn)
    {
        metronomeArmed = metroOn;
        lastEngineMetronomeOn = metroOn;
    }

    playButton.setButtonText (playing ? "Stop" : "Play");
    styleRhythmButton (playButton, true, playing);

    metronomeToggle.setButtonText (metronomeArmed ? "Metronome: On" : "Metronome: Off");
    styleRhythmButton (metronomeToggle, metronomeArmed);

    const auto styleNames = engine.getMetronomeStyles();

    if (metroStyleBox.getNumItems() != styleNames.size())
    {
        updatingControls = true;
        metroStyleBox.clear (juce::dontSendNotification);

        for (int i = 0; i < styleNames.size(); ++i)
            metroStyleBox.addItem (styleNames[i], i + 1);

        updatingControls = false;
    }

    const auto activeStyle = engine.getMetronomeStyle();
    const int styleId = styleNames.indexOf (activeStyle) + 1;

    if (styleId > 0 && metroStyleBox.getSelectedId() != styleId)
    {
        updatingControls = true;
        metroStyleBox.setSelectedId (styleId, juce::dontSendNotification);
        updatingControls = false;
    }

    bool onlyDrums = true, withBass = true, allOn = true;

    for (int p = 0; p < numRhythmParts; ++p)
    {
        const bool on = engine.isRhythmPartEnabled (p);
        if ((p > partPercussion) && on) onlyDrums = false;
        if ((p > partBass) && on) withBass = false;
        if (! on && p <= partPercussion) onlyDrums = false;
        if (! on && p <= partBass) withBass = false;
        if (! on) allOn = false;
    }

    int matched = -1;
    if (onlyDrums) matched = 0;
    else if (withBass) matched = 1;
    else if (allOn) matched = 2;

    currentPreset = matched;
    styleRhythmButton (presetDrums, currentPreset == 0);
    styleRhythmButton (presetDrumsBass, currentPreset == 1);
    styleRhythmButton (presetFull, currentPreset == 2);
    styleRhythmButton (levelsToggle, levelsOpen);

    auto updateGroup = [this, current] (juce::OwnedArray<juce::TextButton>& buttons,
                                        const std::array<int, 4>& indices)
    {
        for (int i = 0; i < buttons.size() && i < 4; ++i)
        {
            const bool on = indices[(size_t) i] >= 0 && indices[(size_t) i] == current;
            styleRhythmButton (*buttons[i], on);
        }
    };

    updateGroup (introButtons, introSectionIndex);
    updateGroup (mainButtons, mainSectionIndex);
    updateGroup (endingButtons, endingSectionIndex);
    styleRhythmButton (fillButton, fillSectionIndex >= 0 && current == fillSectionIndex);

    if (lastBpm != bpm || lastCurrentSection != current || lastPlaying != playing
        || lastMetronome != metronomeArmed || lastPreset != currentPreset)
    {
        lastBpm = bpm;
        lastCurrentSection = current;
        lastPlaying = playing;
        lastMetronome = metronomeArmed;
        lastPreset = currentPreset;
        repaint();
    }
}

void RhythmView::timerCallback()
{
    if (! isVisible())
        return;

    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    bool anySlewing = false;

    for (int i = 0; i < numRhythmParts; ++i)
        if (partSlewing[(size_t) i])
            anySlewing = true;

    const double dtMs = lastFineMs > 0.0 ? juce::jlimit (5.0, 100.0, nowMs - lastFineMs) : 33.0;

    if (! anySlewing)
        lastFineMs = 0.0;
    else
        lastFineMs = nowMs;

    bool moved = false;
    bool activeGlow = false;

    for (int i = 0; i < numRhythmParts; ++i)
    {
        if (! partSlewing[(size_t) i])
            continue;

        const float target = partTargets[(size_t) i];
        const float diff = target - partLevels[(size_t) i];

        if (fineMode == 0 || std::abs (diff) < 0.0015f)
        {
            partLevels[(size_t) i] = target;
            partSlewing[(size_t) i] = false;
            engine.setRhythmPartGain (i, gainForLevel (target));
        }
        else
        {
            partLevels[(size_t) i] = juce::jlimit (0.0f, 1.0f,
                                                   partLevels[(size_t) i]
                                                       + diff * (float) rhythmFineAlpha (fineMode, dtMs));
            engine.setRhythmPartGain (i, gainForLevel (partLevels[(size_t) i]));

            if (fineMode >= 3)
                activeGlow = true;
        }

        moved = true;
    }

    if (moved || activeGlow)
        repaint();

    const bool playingNow = engine.isRhythmPlaying();

    // If an Ending stopped the rhythm, stop the shared metronome too.
    if (lastPlaying && ! playingNow && engine.isMetronomeOn())
    {
        engine.setMetronomeOn (false);
        lastEngineMetronomeOn = false;
        updateTransportControls();
        repaint();
        return;
    }

    updateTransportControls();

    if (lastPlaying != playingNow)
        repaint();
}

} // namespace surface
