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
bool isStyleExtension (const juce::String& ext)
{
    return ext.equalsIgnoreCase (".prs") || ext.equalsIgnoreCase (".sty");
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

juce::String displayStyleName (const juce::File& file)
{
    return file.getFileNameWithoutExtension();
}

void configureFlatCombo (juce::ComboBox& box)
{
    box.setColour (juce::ComboBox::backgroundColourId, SCol::bg);
    box.setColour (juce::ComboBox::textColourId, SCol::text);
    box.setColour (juce::ComboBox::outlineColourId, SCol::line);
    box.setColour (juce::ComboBox::arrowColourId, SCol::muted);
    box.setColour (juce::ComboBox::focusedOutlineColourId, SCol::primary);
}

juce::Colour readableTextOn (juce::Colour bg)
{
    return bg.getPerceivedBrightness() > 0.62f ? juce::Colour (0xff161a20) : juce::Colours::white;
}

void styleRhythmButton (juce::TextButton& button, bool active, bool danger = false)
{
    // Off = light tint of the Appearance accent, on/solid = its dark accent.
    const auto accent = danger ? SCol::danger : SCol::primary;
    juce::Colour bg;

    if (active)
        bg = accent.darker (Theme::isLight() ? 0.06f : 0.12f);
    else
        bg = accent.interpolatedWith (juce::Colours::white, Theme::isLight() ? 0.78f : 0.82f);

    const auto fg = active ? readableTextOn (bg) : juce::Colour (0xff1b222b);
    button.setAlpha (1.0f);
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::buttonOnColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
}

void styleRhythmButtonBlink (juce::TextButton& button, bool bright)
{
    // Pending sections and Fill always blink as solid red, alternating a
    // bright red phase with a deeper red phase.
    const auto bg = bright ? SCol::danger : SCol::danger.darker (0.32f);
    const auto fg = bright ? readableTextOn (SCol::danger) : juce::Colours::white;
    button.setAlpha (1.0f);
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::buttonOnColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
}

void styleRhythmButtonDisabled (juce::TextButton& button)
{
    const auto bg = SCol::secondary;
    const auto fg = SCol::muted;
    button.setAlpha (1.0f);
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::buttonOnColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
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
    stylesLoaded = false;
    debugRhythm = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_DEBUG", {}) == "1";
    lastPlaying = false;
    lastMetronome = engine.isMetronomeOn();
    lastBpm = juce::roundToInt (engine.getBpm());
    lastCurrentSection = -1;

    for (int i = 0; i < numRhythmParts; ++i)
        engine.setRhythmPartGain (i, gainForLevel (partLevels[(size_t) i]));

    engine.setRhythmReverbPreset (juce::jlimit (0, RhythmPlayer::numReverbPresets() - 1,
                                               AppConfig::get().rhythmReverbPreset));

    configureFlatCombo (categoryBox);
    categoryBox.setTooltip ("Choose a style category first");
    categoryBox.setTextWhenNothingSelected ("Category");
    categoryBox.onChange = [this]
    {
        if (updatingControls)
            return;

        const int previous = currentStyleFileIndex;
        rebuildStyleList (false);

        if (currentStyleFileIndex != previous || currentStyleFileIndex < 0)
        {
            if (stylesLoaded)
                loadSelectedStyle();
            else
            {
                rebuildSectionButtons();
                updatePartButtons();
                updateTransportControls();
                repaint();
            }
        }
        else
            repaint();
    };
    addAndMakeVisible (categoryBox);

    configureFlatCombo (styleBox);
    styleBox.setTooltip ("Choose a beat / style inside the selected category");
    styleBox.setTextWhenNothingSelected ("No styles");
    styleBox.onChange = [this]
    {
        if (updatingControls)
            return;

        const int idx = styleBox.getSelectedItemIndex();

        if (juce::isPositiveAndBelow (idx, (int) filteredStyles.size()))
        {
            const int fileIndex = filteredStyles[(size_t) idx];

            if (fileIndex != currentStyleFileIndex)
            {
                currentStyleFileIndex = fileIndex;

                if (stylesLoaded)
                    loadSelectedStyle();
                else
                    repaint();
            }
        }
    };
    addAndMakeVisible (styleBox);

    searchBox.setMultiLine (false);
    searchBox.setReturnKeyStartsNewLine (false);
    searchBox.setIndents (8, 6);
    searchBox.setFont (uiFont (12.5f));
    searchBox.setColour (juce::TextEditor::backgroundColourId, SCol::bg);
    searchBox.setColour (juce::TextEditor::textColourId, SCol::text);
    searchBox.setColour (juce::TextEditor::outlineColourId, SCol::line);
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId, SCol::primary);
    searchBox.setColour (juce::TextEditor::highlightColourId, SCol::primary.withAlpha (0.25f));
    searchBox.setColour (juce::TextEditor::highlightedTextColourId, SCol::text);
    searchBox.setColour (juce::CaretComponent::caretColourId, SCol::primary);
    searchBox.setTextToShowWhenEmpty ("Search all styles...", SCol::muted);
    searchBox.setTooltip ("Search styles by name across every category");
    searchBox.onTextChange = [this]
    {
        if (updatingControls)
            return;

        const int previous = currentStyleFileIndex;
        rebuildStyleList (true);

        if (currentStyleFileIndex != previous || currentStyleFileIndex < 0)
        {
            if (stylesLoaded)
                loadSelectedStyle();
            else
                repaint();
        }
        else
            repaint();
    };
    searchBox.onReturnKey = [this] { searchBox.giveAwayKeyboardFocus(); };
    searchBox.onEscapeKey = [this]
    {
        searchBox.clear();
        searchBox.giveAwayKeyboardFocus();
    };
    addAndMakeVisible (searchBox);

    refreshStyles.setTooltip ("Rescan the rhythm library");
    styleRhythmButton (refreshStyles, false);
    refreshStyles.onClick = [this]
    {
        scanStyles();

        if (stylesLoaded)
            loadSelectedStyle();
        else
        {
            updateStyleControls();
            rebuildSectionButtons();
            updatePartButtons();
            updateTransportControls();
            repaint();
        }
    };
    addAndMakeVisible (refreshStyles);

    styleRhythmButton (addFolderButton, false);
    addFolderButton.setTooltip ("Import .prs/.sty files, a new category, or a folder; manage styles");
    addFolderButton.onClick = [this] { showImportMenu(); };
    addAndMakeVisible (addFolderButton);

    styleRhythmButton (loadStylesButton, false);
    loadStylesButton.setTooltip ("Load or unload the styles and drum kits from RAM");
    loadStylesButton.onClick = [this]
    {
        if (stylesLoaded)
            unloadStyles();
        else
            loadStyles();
    };
    addAndMakeVisible (loadStylesButton);

    // ---- Metronome (always active, shares the single tempo) ----
    styleRhythmButton (metronomeToggle, false);
    metronomeToggle.setTooltip ("Metronome on or off for the shared tempo");
    metronomeToggle.onClick = [this]
    {
        engine.setMetronomeOn (! engine.isMetronomeOn());
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (metronomeToggle);

    configureFlatCombo (metroStyleBox);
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
    addAndMakeVisible (metroStyleBox);

    // ---- Shared tempo ----
    styleRhythmButton (tapButton, false);
    tapButton.setTooltip ("Tap tempo: 4 taps in 4/4 or 3 in 3/4 starts playback at that tempo");
    tapButton.onClick = [this] { handleTapTempo(); };
    addAndMakeVisible (tapButton);

    tempoSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    tempoSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    tempoSlider.setRange (30.0, 300.0, 1.0);
    tempoSlider.setValue (engine.getBpm(), juce::dontSendNotification);
    tempoSlider.setColour (juce::Slider::trackColourId, SCol::primary);
    tempoSlider.setColour (juce::Slider::backgroundColourId, SCol::secondary);
    tempoSlider.setColour (juce::Slider::thumbColourId, SCol::text);
    tempoSlider.setTooltip ("Tempo");
    tempoSlider.onValueChange = [this]
    {
        if (updatingBpm)
            return;

        tapTimes.clear();
        lastTapMs = 0.0;
        engine.setBpm (std::round (tempoSlider.getValue()));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (tempoSlider);

    styleRhythmButton (bpmDown, false);
    bpmDown.setTooltip ("Decrease tempo");
    bpmDown.onClick = [this]
    {
        tapTimes.clear();
        applyBpmFromControls (std::round (engine.getBpm()) - 1.0);
    };
    addAndMakeVisible (bpmDown);

    bpmEditor.setMultiLine (false);
    bpmEditor.setReturnKeyStartsNewLine (false);
    bpmEditor.setJustification (juce::Justification::centred);
    bpmEditor.setInputRestrictions (3, "0123456789");
    bpmEditor.setFont (uiFont (14.0f, true));
    bpmEditor.setIndents (4, 6);
    bpmEditor.setColour (juce::TextEditor::backgroundColourId, SCol::bg);
    bpmEditor.setColour (juce::TextEditor::textColourId, SCol::text);
    bpmEditor.setColour (juce::TextEditor::outlineColourId, SCol::line);
    bpmEditor.setColour (juce::TextEditor::focusedOutlineColourId, SCol::primary);
    bpmEditor.setColour (juce::CaretComponent::caretColourId, SCol::primary);
    bpmEditor.setText (juce::String (juce::roundToInt (engine.getBpm())), false);
    bpmEditor.setTooltip ("Type a tempo from 30 to 300 BPM and press Enter");
    bpmEditor.onReturnKey = [this] { commitBpmEditor(); bpmEditor.giveAwayKeyboardFocus(); };
    bpmEditor.onFocusLost = [this] { commitBpmEditor(); };
    bpmEditor.onEscapeKey = [this]
    {
        bpmEditor.setText (juce::String (juce::roundToInt (engine.getBpm())), false);
        bpmEditor.giveAwayKeyboardFocus();
    };
    addAndMakeVisible (bpmEditor);

    styleRhythmButton (bpmUp, false);
    bpmUp.setTooltip ("Increase tempo");
    bpmUp.onClick = [this]
    {
        tapTimes.clear();
        applyBpmFromControls (std::round (engine.getBpm()) + 1.0);
    };
    addAndMakeVisible (bpmUp);

    configureFlatCombo (reverbBox);
    reverbBox.setTooltip ("Reverb type for the rhythm drums only (never goes to plugins)");
    reverbBox.onChange = [this]
    {
        if (updatingControls)
            return;

        const int idx = reverbBox.getSelectedItemIndex();

        if (idx >= 0)
        {
            AppConfig::get().rhythmReverbPreset = idx;
            AppConfig::get().save();
            engine.setRhythmReverbPreset (idx);
        }
    };
    addAndMakeVisible (reverbBox);
    {
        const auto names = RhythmPlayer::getReverbPresetNames();

        for (int i = 0; i < names.size(); ++i)
            reverbBox.addItem (names[i], i + 1);

        reverbBox.setSelectedItemIndex (juce::jlimit (0, juce::jmax (0, names.size() - 1),
                                                      AppConfig::get().rhythmReverbPreset),
                                        juce::dontSendNotification);
    }

    // ---- Transport buttons (icons + Fill + Sync Start) ----
    startButton.getProperties().set ("iconOnly", true);
    startButton.setTooltip ("Start styles");
    styleRhythmButton (startButton, false);
    startButton.onClick = [this]
    {
        if (! stylesLoaded)
            return;

        engine.disarmRhythmSyncStart();
        engine.setRhythmPlaying (true);
        juce::Logger::writeToLog ("[surface] rhythm transport: play bpm="
                                  + juce::String (juce::roundToInt (engine.getBpm())));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (startButton);

    stopButton.getProperties().set ("iconOnly", true);
    stopButton.setTooltip ("Stop styles at the next bar");
    styleRhythmButton (stopButton, false);
    stopButton.onClick = [this]
    {
        if (! stylesLoaded || ! engine.isRhythmPlaying())
            return;

        engine.requestRhythmStop();
        engine.disarmRhythmSyncStart();
        juce::Logger::writeToLog ("[surface] rhythm transport: stop requested (next bar)");
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (stopButton);

    styleRhythmButton (fillButton, false);
    fillButton.setTooltip ("Play a fill, then return to the current main");
    fillButton.onClick = [this]
    {
        if (! stylesLoaded)
            return;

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
            updateTransportControls();
            repaint();
        }
    };
    addAndMakeVisible (fillButton);

    styleRhythmButton (syncStartButton, false);
    syncStartButton.setTooltip ("Wait for the next MIDI note, then start the style on a new bar");
    syncStartButton.onClick = [this]
    {
        if (engine.isRhythmSyncStartArmed())
            engine.disarmRhythmSyncStart();
        else if (stylesLoaded && ! engine.isRhythmPlaying() && engine.getRhythmStyle() != nullptr)
            engine.armRhythmSyncStart();

        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (syncStartButton);

    styleRhythmButton (levelsToggle, levelsOpen);
    levelsToggle.setTooltip ("Show or hide the Drum/Percussion horizontal faders");
    levelsToggle.onClick = [this]
    {
        if (! stylesLoaded)
            return;

        levelsOpen = ! levelsOpen;
        AppConfig::get().rhythmFadersOpen = levelsOpen;
        AppConfig::get().save();
        resized();
        updatePartButtons();
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (levelsToggle);

    // ---- Sections ----
    auto setupSectionButton = [this] (juce::TextButton& b, RhythmSectionRole role, int letter)
    {
        styleRhythmButton (b, false);
        b.onClick = [this, role, letter]
        {
            if (! stylesLoaded)
                return;

            if (auto* style = engine.getRhythmStyle())
            {
                const int idx = style->findSection (role, letter);

                if (idx >= 0 && ! style->sections[(size_t) idx].notes.empty())
                {
                    engine.requestRhythmSection (idx, false);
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

    for (int i = 0; i < numRhythmParts; ++i)
    {
        auto* b = partButtons.add (new juce::TextButton (rhythmPartName (i)));
        styleRhythmButton (*b, false);
        b->onClick = [this, i]
        {
            engine.setRhythmPartEnabled (i, ! engine.isRhythmPartEnabled (i));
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

RhythmView::Layout RhythmView::computeLayout() const
{
    Layout L;
    const int W = getWidth();
    const int H = getHeight();
    L.compact = W < 900;
    L.cardX = 16;
    L.cardY = 12;
    L.cardW = juce::jmax (280, W - 32);
    L.cardH = juce::jmax (320, H - 24);
    L.left = L.cardX + 24;
    L.right = L.cardX + L.cardW - 24;
    L.innerW = juce::jmax (160, L.right - L.left);
    const int gap = 6;

    // Metronome row (compact, always active)
    L.metTitle = { L.left, 18, 82, 30 };
    L.metroToggle = { L.metTitle.getRight() + 4, 18, 146, 30 };
    L.metroLabel = { L.metroToggle.getRight() + 12, 18, 102, 30 };
    L.metroStyle = { L.metroLabel.getRight() + 4, 18, L.compact ? 150 : 190, 30 };

    // Styles header row
    const int stylesY = 56;
    L.stylesLabel = { L.left, stylesY, L.compact ? 44 : 48, 30 };
    L.loadStyles = { L.stylesLabel.getRight() + 4, stylesY, L.compact ? 64 : 78, 30 };

    int x = L.loadStyles.getRight() + (L.compact ? 8 : 12);
    L.categoryLabel = { x, stylesY, L.compact ? 48 : 54, 30 };
    x = L.categoryLabel.getRight() + 2;
    L.category = { x, stylesY, L.compact ? 104 : 122, 30 };
    x = L.category.getRight() + 8;
    L.styleLabel = { x, stylesY, L.compact ? 28 : 32, 30 };
    x = L.styleLabel.getRight() + 2;

    const int searchW = L.compact ? 126 : 164;
    const int importW = L.compact ? 72 : 88;
    const int refreshW = L.compact ? 64 : 74;
    L.refresh = { L.right - refreshW, stylesY, refreshW, 30 };
    L.importer = { L.refresh.getX() - gap - importW, stylesY, importW, 30 };
    L.search = { L.importer.getX() - gap - searchW, stylesY, searchW, 30 };
    L.style = { x, stylesY, juce::jmax (90, L.search.getX() - gap - x), 30 };

    // Tempo + reverb row
    const int tempoY = 94;
    int tx = L.left;
    L.tap = { tx, tempoY, 60, 34 };
    tx += 66;
    const int sliderW = L.compact ? 180 : 240;
    L.tempoSlider = { tx, tempoY, sliderW, 34 };
    tx += sliderW + 6;
    L.bpmMinus = { tx, tempoY, 34, 34 };
    tx += 38;
    L.bpmEditor = { tx, tempoY, 66, 34 };
    tx += 70;
    L.bpmPlus = { tx, tempoY, 34, 34 };

    const int reverbW = L.compact ? 150 : 190;
    L.reverbBox = { L.right - reverbW, tempoY, reverbW, 34 };
    L.reverbLabel = { L.reverbBox.getX() - 58, tempoY, 54, 34 };

    // Section row: Intro A-D, Main A-D, Ending A-D on one line, grouped.
    L.sectionY = 136;
    L.sectionH = 68;
    {
        const int innerGap = L.compact ? 3 : 4;
        const int groupGap = L.compact ? 12 : 18;
        const int maxBw = L.sectionH;
        const int bw = juce::jlimit (36, maxBw,
                                     (L.innerW - 2 * groupGap - 9 * innerGap) / 12);
        const int used = 12 * bw + 9 * innerGap + 2 * groupGap;
        int sx = L.left + juce::jmax (0, (L.innerW - used) / 2);

        for (int g = 0; g < 3; ++g)
        {
            for (int i = 0; i < 4; ++i)
            {
                L.sectionButtons[(size_t) (g * 4 + i)] = { sx, L.sectionY, bw, L.sectionH };
                sx += bw + (i == 3 ? (g < 2 ? groupGap : 0) : innerGap);
            }
        }
    }

    // Transport row: Start, Stop, Fill, Sync Start, Levels
    L.transportY = 214;
    {
        const int bw = L.compact ? 48 : 54;
        const int fillW = L.compact ? 76 : 86;
        const int syncW = L.compact ? 96 : 112;
        const int gapW = 8;
        const int total = bw + gapW + bw + gapW + fillW + gapW + syncW;
        int sx = L.left + juce::jmax (0, (L.innerW - total) / 2);
        L.start = { sx, L.transportY, bw, 42 };
        sx += bw + gapW;
        L.stop = { sx, L.transportY, bw, 42 };
        sx += bw + gapW;
        L.fill = { sx, L.transportY, fillW, 42 };
        sx += fillW + gapW;
        L.syncStart = { sx, L.transportY, syncW, 42 };
        L.levelsToggle = { L.right - (L.compact ? 76 : 88), L.transportY, L.compact ? 76 : 88, 42 };
    }

    const int areaTop = L.transportY + 52;
    const int areaBottom = L.cardY + L.cardH - 16;
    const int areaH = juce::jmax (70, areaBottom - areaTop);
    L.faderArea = { L.left, areaTop, L.innerW, areaH };
    L.infoArea = L.faderArea;
    return L;
}

juce::Rectangle<int> RhythmView::fadersContentArea() const
{
    return computeLayout().faderArea;
}

void RhythmView::ensureRhythmLibrary()
{
    auto ownDir = engine.getAppDir().getChildFile ("rhythms");
    ownDir.createDirectory();
    const auto seededMarker = ownDir.getChildFile (".library-seeded");

    if (seededMarker.existsAsFile())
        return;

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
    {
        seededMarker.replaceWithText ("Surface rhythm library initialised");
        return;
    }

    const auto legacy = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                            .getChildFile ("JJazzLab")
                            .getChildFile ("Rhythms");

    if (legacy.isDirectory())
    {
        copyStylesRecursively (legacy, ownDir);
        seededMarker.replaceWithText ("Surface rhythm library initialised");
    }
}

juce::String RhythmView::categoryForFile (const juce::File& file) const
{
    const auto lib = engine.getAppDir().getChildFile ("rhythms");
    const auto rel = file.getParentDirectory().getRelativePathFrom (lib);

    if (rel.isEmpty() || rel == ".")
        return "Other";

    juce::String normalised = rel;
    normalised = normalised.replaceCharacter ('\\', '/');
    auto parts = juce::StringArray::fromTokens (normalised, "/", "");
    parts.removeEmptyStrings();

    if (parts.isEmpty())
        return "Other";

    return parts.joinIntoString (" / ");
}

juce::String RhythmView::sanitiseCategoryName (const juce::String& name) const
{
    const auto trimmed = name.trim();
    juce::String out;
    bool lastSpace = true;

    for (int i = 0; i < trimmed.length() && out.length() < 64; ++i)
    {
        const auto ch = trimmed[i];
        const bool invalid = ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?'
                             || ch == '"' || ch == '<' || ch == '>' || ch == '|'
                             || (ch == '.' && out.isEmpty());

        if (invalid)
            continue;

        if (ch == ' ' || ch == '\t')
        {
            if (! lastSpace)
                out << ' ';

            lastSpace = true;
        }
        else
        {
            out << ch;
            lastSpace = false;
        }
    }

    out = out.trimEnd();

    if (out == "." || out == "..")
        return {};

    return out;
}

void RhythmView::scanStyles()
{
    stylesScanned = true;
    ++libraryRevision;
    ensureRhythmLibrary();

    const auto dir = engine.getAppDir().getChildFile ("rhythms");
    juce::Array<juce::File> all;
    dir.findChildFiles (all, juce::File::findFiles, true, "*");

    styleFiles.clear();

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
        int okCount = 0;
        int failCount = 0;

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

    std::vector<juce::String> cats;

    for (const auto& f : styleFiles)
    {
        const auto cat = categoryForFile (f);

        if (std::find (cats.begin(), cats.end(), cat) == cats.end())
            cats.push_back (cat);
    }

    std::sort (cats.begin(), cats.end(), [] (const juce::String& a, const juce::String& b)
    {
        return a.compareIgnoreCase (b) < 0;
    });

    categories.clear();

    for (const auto& c : cats)
        categories.add (c);

    int desiredIndex = -1;

    if (currentStyleFileIndex >= 0 && currentStyleFileIndex < (int) styleFiles.size()
        && styleFiles[(size_t) currentStyleFileIndex].existsAsFile())
        desiredIndex = currentStyleFileIndex;

    if (desiredIndex < 0)
    {
        const auto previousPath = AppConfig::get().rhythmStylePath;

        if (previousPath.isNotEmpty())
            for (int i = 0; i < (int) styleFiles.size(); ++i)
                if (styleFiles[(size_t) i].getFullPathName() == previousPath)
                {
                    desiredIndex = i;
                    break;
                }
    }

    if (desiredIndex < 0 && ! styleFiles.empty())
        desiredIndex = 0;

    juce::String desiredCategory;

    if (desiredIndex >= 0)
        desiredCategory = categoryForFile (styleFiles[(size_t) desiredIndex]);

    updatingControls = true;
    categoryBox.clear (juce::dontSendNotification);

    for (int i = 0; i < categories.size(); ++i)
        categoryBox.addItem (categories[i], i + 1);

    int categoryIndex = 0;

    if (desiredCategory.isNotEmpty())
        for (int i = 0; i < categories.size(); ++i)
            if (categories[i] == desiredCategory)
            {
                categoryIndex = i;
                break;
            }

    if (categories.isEmpty())
        categoryBox.setTextWhenNothingSelected ("No categories");
    else
    {
        categoryBox.setTextWhenNothingSelected ("Category");
        categoryBox.setSelectedItemIndex (categoryIndex, juce::dontSendNotification);
    }

    updatingControls = false;
    rebuildStyleList (false);

    if (desiredIndex >= 0 && currentStyleFileIndex != desiredIndex)
    {
        if (searchBox.getText().trim().isEmpty())
        {
            for (int k = 0; k < (int) filteredStyles.size(); ++k)
                if (filteredStyles[(size_t) k] == desiredIndex)
                {
                    updatingControls = true;
                    styleBox.setSelectedItemIndex (k, juce::dontSendNotification);
                    updatingControls = false;
                    currentStyleFileIndex = desiredIndex;
                    break;
                }
        }
    }

    rebuildSectionButtons();
    updateTransportControls();
    repaint();
}

void RhythmView::rebuildStyleList (bool keepSelection)
{
    const int previous = currentStyleFileIndex;
    const auto search = searchBox.getText().trim();
    std::vector<int> indices;
    std::vector<juce::String> labels;

    if (search.isNotEmpty())
    {
        auto tokens = juce::StringArray::fromTokens (search, " ", "");
        tokens.removeEmptyStrings();

        for (int i = 0; i < (int) styleFiles.size(); ++i)
        {
            const auto cat = categoryForFile (styleFiles[(size_t) i]);
            const auto name = displayStyleName (styleFiles[(size_t) i]);
            const auto haystack = (cat + " " + name).toLowerCase();
            bool all = true;

            for (int t = 0; t < tokens.size(); ++t)
                if (! haystack.contains (tokens[t].toLowerCase()))
                {
                    all = false;
                    break;
                }

            if (all)
            {
                indices.push_back (i);
                labels.push_back ((cat == "Other" ? juce::String() : cat + "  /  ") + name);
            }
        }
    }
    else
    {
        const int catIdx = categoryBox.getSelectedItemIndex();
        const auto cat = juce::isPositiveAndBelow (catIdx, categories.size())
                             ? categories[catIdx] : juce::String();

        for (int i = 0; i < (int) styleFiles.size(); ++i)
            if (categoryForFile (styleFiles[(size_t) i]) == cat)
            {
                indices.push_back (i);
                labels.push_back (displayStyleName (styleFiles[(size_t) i]));
            }
    }

    filteredStyles = indices;

    updatingControls = true;
    styleBox.clear (juce::dontSendNotification);

    for (int k = 0; k < (int) filteredStyles.size(); ++k)
        styleBox.addItem (labels[(size_t) k], k + 1);

    int selected = -1;

    if (keepSelection && previous >= 0)
        for (int k = 0; k < (int) filteredStyles.size(); ++k)
            if (filteredStyles[(size_t) k] == previous)
            {
                selected = k;
                break;
            }

    if (selected < 0 && ! filteredStyles.empty())
        selected = 0;

    if (filteredStyles.empty())
    {
        styleBox.setTextWhenNothingSelected (search.isNotEmpty() ? "No matching styles" : "No styles - import one");
        styleBox.setSelectedId (0, juce::dontSendNotification);
        currentStyleFileIndex = -1;
    }
    else
    {
        styleBox.setTextWhenNothingSelected ("Style");
        styleBox.setSelectedItemIndex (selected, juce::dontSendNotification);
        currentStyleFileIndex = filteredStyles[(size_t) selected];
    }

    updatingControls = false;
}

void RhythmView::loadSelectedStyle()
{
    if (! stylesLoaded)
    {
        engine.clearRhythmStyle();
        lastMainIndex = -1;
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
        return;
    }

    if (currentStyleFileIndex < 0 || currentStyleFileIndex >= (int) styleFiles.size())
    {
        engine.clearRhythmStyle();
        lastStyleName.clear();
        lastMainIndex = -1;
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
        return;
    }

    const auto file = styleFiles[(size_t) currentStyleFileIndex];
    std::shared_ptr<RhythmStyleData> style;
    juce::String error;

    if (! RhythmStyleLoader::load (file, style, error))
    {
        juce::Logger::writeToLog ("[surface] rhythm style load failed: "
                                  + file.getFullPathName() + " - " + error);
        engine.clearRhythmStyle();
        lastStyleName.clear();
        lastMainIndex = -1;
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
        return;
    }

    engine.setRhythmStyle (style);
    const int mainIndex = style->findSection (RhythmSectionRole::main, 0);

    if (mainIndex >= 0)
        engine.requestRhythmSection (mainIndex, false);

    AppConfig::get().rhythmStylePath = file.getFullPathName();
    AppConfig::get().save();

    if (lastStyleName != file.getFileNameWithoutExtension())
        juce::Logger::writeToLog ("[surface] rhythm style loaded: " + style->name
                                  + " ppq=" + juce::String (style->ppq)
                                  + " " + juce::String (style->timeSigNum) + "/" + juce::String (style->timeSigDen)
                                  + " sections=" + juce::String ((int) style->sections.size())
                                  + " category=" + categoryForFile (file));

    lastStyleName = file.getFileNameWithoutExtension();
    lastMainIndex = -1;
    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
    repaint();
}

void RhythmView::loadStyles()
{
    if (stylesLoaded)
        return;

    if (! stylesScanned)
        scanStyles();

    if (currentStyleFileIndex < 0 && ! styleFiles.empty())
        rebuildStyleList (true);

    const bool ok = engine.loadRhythmKits();
    stylesLoaded = ok && engine.areRhythmKitsLoaded();

    if (! stylesLoaded)
    {
        juce::Logger::writeToLog ("[surface] rhythm styles could not load drum kits");
        updateStyleControls();
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
        return;
    }

    juce::Logger::writeToLog ("[surface] rhythm styles loaded (kits in RAM)");

    if (currentStyleFileIndex < 0 && ! styleFiles.empty())
    {
        currentStyleFileIndex = 0;
        rebuildStyleList (true);
    }

    loadSelectedStyle();
    updateStyleControls();
    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
    resized();
    repaint();
}

void RhythmView::unloadStyles()
{
    if (! stylesLoaded)
        return;

    engine.disarmRhythmSyncStart();
    engine.setRhythmPlaying (false);
    engine.clearRhythmStyle();
    engine.unloadRhythmKits();
    stylesLoaded = false;
    lastStyleName.clear();
    lastMainIndex = -1;
    lastPlaying = false;
    lastStopPending = false;
    lastSyncArmed = false;
    tapTimes.clear();
    lastTapMs = 0.0;

    juce::Logger::writeToLog ("[surface] rhythm styles unloaded");

    rebuildSectionButtons();
    updatePartButtons();
    updateStyleControls();
    updateTransportControls();
    resized();
    repaint();
}

void RhythmView::updateStyleControls()
{
    loadStylesButton.setButtonText (stylesLoaded ? "Unload" : "Load");
    styleRhythmButton (loadStylesButton, stylesLoaded);
    rebuildSectionButtons();
    updatePartButtons();
    updateTransportControls();
}

void RhythmView::selectStyleFile (const juce::File& file)
{
    updatingControls = true;
    searchBox.clear();
    updatingControls = false;

    scanStyles();

    int found = -1;

    for (int i = 0; i < (int) styleFiles.size(); ++i)
        if (styleFiles[(size_t) i] == file)
        {
            found = i;
            break;
        }

    if (found < 0)
    {
        repaint();
        return;
    }

    currentStyleFileIndex = found;
    const auto cat = categoryForFile (file);

    for (int c = 0; c < categories.size(); ++c)
        if (categories[c] == cat)
        {
            updatingControls = true;
            categoryBox.setSelectedItemIndex (c, juce::dontSendNotification);
            updatingControls = false;
            break;
        }

    rebuildStyleList (true);

    if (stylesLoaded)
        loadSelectedStyle();
    else
    {
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
    }

    repaint();
}

void RhythmView::rebuildSectionButtons()
{
    introSectionIndex.fill (-1);
    mainSectionIndex.fill (-1);
    endingSectionIndex.fill (-1);
    fillSectionIndex = -1;

    auto* style = stylesLoaded ? engine.getRhythmStyle() : nullptr;

    auto configureButton = [style] (juce::TextButton* b, int sectionIdx)
    {
        if (b == nullptr)
            return;

        bool ok = false;

        if (style != nullptr && juce::isPositiveAndBelow (sectionIdx, (int) style->sections.size()))
            ok = ! style->sections[(size_t) sectionIdx].notes.empty();

        b->setEnabled (ok);

        if (ok)
            styleRhythmButton (*b, false);
        else
            styleRhythmButtonDisabled (*b);
    };

    if (style != nullptr)
    {
        for (int i = 0; i < 4; ++i)
        {
            introSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::intro, i);
            mainSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::main, i);
            endingSectionIndex[(size_t) i] = style->findSection (RhythmSectionRole::ending, i);
            configureButton (introButtons[i], introSectionIndex[(size_t) i]);
            configureButton (mainButtons[i], mainSectionIndex[(size_t) i]);
            configureButton (endingButtons[i], endingSectionIndex[(size_t) i]);
        }

        for (int i = 0; i < (int) style->sections.size(); ++i)
            if (style->sections[(size_t) i].role == RhythmSectionRole::fill
                && ! style->sections[(size_t) i].notes.empty())
            {
                fillSectionIndex = i;
                break;
            }
    }
    else
    {
        for (int i = 0; i < 4; ++i)
        {
            if (auto* b = introButtons[i]) configureButton (b, -1);
            if (auto* b = mainButtons[i]) configureButton (b, -1);
            if (auto* b = endingButtons[i]) configureButton (b, -1);
        }
    }
}

float RhythmView::gainForLevel (float level) const noexcept
{
    return rhythmGainForLevel (level);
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

void RhythmView::updatePartButtons()
{
    auto* style = stylesLoaded ? engine.getRhythmStyle() : nullptr;

    for (int part = 0; part < numRhythmParts; ++part)
    {
        auto* b = partButtons[part];

        if (b == nullptr)
            continue;

        const bool on = engine.isRhythmPartEnabled (part);
        const bool hasNotes = style != nullptr && style->hasPart (part);
        const bool usable = stylesLoaded && levelsOpen && hasNotes;
        b->setVisible (stylesLoaded && levelsOpen);
        b->setEnabled (usable);

        if (usable)
            styleRhythmButton (*b, on);
        else
            styleRhythmButtonDisabled (*b);
    }
}

int RhythmView::partAtPoint (juce::Point<int> point) const
{
    if (! stylesLoaded || ! levelsOpen)
        return -1;

    for (int i = 0; i < numRhythmParts; ++i)
        if (partTanks[(size_t) i].contains (point))
            return i;

    return -1;
}

void RhythmView::resized()
{
    const Layout L = computeLayout();

    categoryBox.setBounds (L.category);
    styleBox.setBounds (L.style);
    searchBox.setBounds (L.search);
    refreshStyles.setBounds (L.refresh);
    addFolderButton.setBounds (L.importer);
    loadStylesButton.setBounds (L.loadStyles);

    metronomeToggle.setBounds (L.metroToggle);
    metroStyleBox.setBounds (L.metroStyle);

    tapButton.setBounds (L.tap);
    tempoSlider.setBounds (L.tempoSlider);
    bpmDown.setBounds (L.bpmMinus);
    bpmEditor.setBounds (L.bpmEditor);
    bpmUp.setBounds (L.bpmPlus);
    reverbBox.setBounds (L.reverbBox);

    for (int i = 0; i < 4; ++i)
    {
        if (i < introButtons.size()) introButtons[i]->setBounds (L.sectionButtons[(size_t) i]);
        if (i < mainButtons.size()) mainButtons[i]->setBounds (L.sectionButtons[(size_t) (i + 4)]);
        if (i < endingButtons.size()) endingButtons[i]->setBounds (L.sectionButtons[(size_t) (i + 8)]);
    }

    startButton.setBounds (L.start);
    stopButton.setBounds (L.stop);
    fillButton.setBounds (L.fill);
    syncStartButton.setBounds (L.syncStart);
    levelsToggle.setBounds (L.levelsToggle);

    if (stylesLoaded && levelsOpen)
    {
        const int blockW = juce::jlimit (280, 540, L.innerW / 2);
        const int blockX = L.left + juce::jmax (0, (L.innerW - blockW) / 2);
        const int rowH = 40;
        const int rowGap = 14;
        const int totalH = 2 * rowH + rowGap;
        const int top = L.faderArea.getY() + juce::jmax (8, (L.faderArea.getHeight() - totalH) / 2);

        for (int i = 0; i < numRhythmParts; ++i)
        {
            const int rowY = top + i * (rowH + rowGap);
            const auto tank = juce::Rectangle<int> (blockX, rowY + 2, blockW, 36);
            partTanks[(size_t) i] = tank;

            if (auto* b = partButtons[i])
                b->setBounds (blockX - 104, rowY + 6, 94, 28);
        }
    }
    else
    {
        for (int i = 0; i < numRhythmParts; ++i)
        {
            partTanks[(size_t) i] = {};
            if (auto* b = partButtons[i])
                b->setBounds ({});
        }
    }
}

void RhythmView::paint (juce::Graphics& g)
{
    g.fillAll (SCol::bg);

    const Layout L = computeLayout();
    const auto card = juce::Rectangle<float> ((float) L.cardX, (float) L.cardY,
                                              (float) L.cardW, (float) L.cardH);
    drawCardShadow (g, card, 10.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (card, 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (14.5f, true));
    g.drawText ("Metronome", L.metTitle, juce::Justification::centredLeft);
    g.drawText ("Styles", L.stylesLabel, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawText ("Metronome style", L.metroLabel, juce::Justification::centredLeft);
    g.drawText ("Category", L.categoryLabel, juce::Justification::centredLeft);
    g.drawText ("Style", L.styleLabel, juce::Justification::centredLeft);
    g.drawText ("Reverb", L.reverbLabel, juce::Justification::centredLeft);

    if (stylesLoaded && levelsOpen)
    {
        for (int i = 0; i < numRhythmParts; ++i)
            drawPartFader (g, i);
    }
    else
    {
        drawStylePanel (g);
    }
}

void RhythmView::drawStylePanel (juce::Graphics& g) const
{
    const Layout L = computeLayout();
    const auto area = L.infoArea;

    if (area.getHeight() < 50)
        return;

    g.setColour (SCol::bg.withAlpha (0.7f));
    g.fillRoundedRectangle (area.toFloat(), 8.0f);

    const int pad = 18;
    const int x = area.getX() + pad;
    const int w = area.getWidth() - pad * 2;
    int y = area.getY() + 16;

    if (! stylesLoaded)
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("Styles are unloaded", x, y, w, 22, juce::Justification::centredLeft);
        y += 30;
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawFittedText ("The metronome is always ready and follows the shared tempo above. "
                          "Click Load beside Styles to load the style player and stereo drum kits into RAM, "
                          "or Unload to free that memory when you are done.",
                          x, y, w, 44, juce::Justification::topLeft, 3);
        y += 50;
        g.setFont (uiFont (11.0f));
        g.drawFittedText ("Space toggles the metronome while Styles are unloaded. "
                          "When Styles are loaded, Space and the Play/Stop buttons control the style only.",
                          x, y, w, 32, juce::Justification::topLeft, 2);
        return;
    }

    auto* style = engine.getRhythmStyle();

    if (style == nullptr)
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("No style selected", x, y, w, 22, juce::Justification::centredLeft);
        y += 30;
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawFittedText ("Choose a category and then a style above. Use Search to find a style across every category, "
                          "or Import... to add more .prs / .sty styles.",
                          x, y, w, 44, juce::Justification::topLeft, 3);
        return;
    }

    const auto file = style->path.isNotEmpty() ? juce::File (style->path) : juce::File (style->name);
    const auto cat = categoryForFile (file);
    const int mainIdx = style->findSection (RhythmSectionRole::main, 0);
    int mainBars = 0;

    if (mainIdx >= 0 && style->barTicks > 0)
        mainBars = juce::jmax (1, (int) std::round ((double) style->sections[(size_t) mainIdx].lengthTicks
                                                     / (double) style->barTicks));

    g.setColour (SCol::text);
    g.setFont (uiFont (14.0f, true));
    g.drawText (displayStyleName (file), x, y, w, 22, juce::Justification::centredLeft);

    juce::String meta = (cat == "Other" ? juce::String() : cat + "   -   ");
    meta << juce::String (style->timeSigNum) << "/" << juce::String (style->timeSigDen);

    if (mainBars > 0)
        meta << "   -   Main = " << juce::String (mainBars) << (mainBars == 1 ? " bar" : " bars");

    meta << "   -   " << juce::String ((int) style->sections.size()) << " sections";
    g.setColour (SCol::muted);
    g.setFont (uiFont (11.5f));
    g.drawText (meta, x, y + 22, w, 18, juce::Justification::centredLeft);
    y += 52;

    juce::String introList, mainList, endingList;

    for (int letter = 0; letter < 4; ++letter)
    {
        const int ii = style->findSection (RhythmSectionRole::intro, letter);
        const int mi = style->findSection (RhythmSectionRole::main, letter);
        const int ei = style->findSection (RhythmSectionRole::ending, letter);
        const auto suffix = juce::String::charToString ((juce::juce_wchar) ('A' + letter));

        if (ii >= 0 && ! style->sections[(size_t) ii].notes.empty())
            introList << (introList.isEmpty() ? "" : "  ") << suffix;
        if (mi >= 0 && ! style->sections[(size_t) mi].notes.empty())
            mainList << (mainList.isEmpty() ? "" : "  ") << suffix;
        if (ei >= 0 && ! style->sections[(size_t) ei].notes.empty())
            endingList << (endingList.isEmpty() ? "" : "  ") << suffix;
    }

    int fillCount = 0;

    for (const auto& s : style->sections)
        if (s.role == RhythmSectionRole::fill && ! s.notes.empty())
            ++fillCount;

    auto drawInfoRow = [&] (const juce::String& label, const juce::String& value)
    {
        g.setColour (SCol::muted);
        g.setFont (uiFont (11.0f, true));
        g.drawText (label, x, y, 78, 20, juce::Justification::centredLeft);
        g.setColour (SCol::text);
        g.setFont (uiFont (12.0f));
        g.drawText (value, x + 82, y, w - 82, 20, juce::Justification::centredLeft);
        y += 24;
    };

    juce::String sectionsText = "Intro: " + (introList.isEmpty() ? juce::String ("-") : introList)
                                + "     Main: " + (mainList.isEmpty() ? juce::String ("-") : mainList)
                                + "     Ending: " + (endingList.isEmpty() ? juce::String ("-") : endingList)
                                + "     Fills: " + juce::String (fillCount);
    drawInfoRow ("Sections", sectionsText);

    juce::String partsList;

    for (int p = 0; p < numRhythmParts; ++p)
        if (style->hasPart (p))
            partsList << (partsList.isEmpty() ? "" : "  -  ") << rhythmPartName (p);

    drawInfoRow ("Parts", partsList.isEmpty() ? juce::String ("No drum or percussion notes in this style") : partsList);
    drawInfoRow ("Levels", "Levels opens the horizontal Drums and Percussion faders.");

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("Tap tempo, the tempo slider or type a BPM; after the last tap for the time signature it starts "
                      "on beat. Sync Start waits for the next MIDI note. Space controls styles when loaded.",
                      x, y + 2, w, 34, juce::Justification::topLeft, 2);
}

void RhythmView::drawPartFader (juce::Graphics& g, int part)
{
    const auto tank = partTanks[(size_t) part];

    if (tank.isEmpty())
        return;

    static const juce::Colour partCols[numRhythmParts] {
        juce::Colour (0xff2fd8c5), juce::Colour (0xff8b7cf6)
    };

    const auto colour = partCols[juce::jlimit (0, numRhythmParts - 1, part)];
    const auto r = tank.toFloat();
    const float level = juce::jlimit (0.0f, 1.0f, partLevels[(size_t) part]);
    const float radius = juce::jmin (15.0f, r.getHeight() * 0.5f);

    g.setColour (SCol::secondary);
    g.fillRoundedRectangle (r, radius);

    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const bool perfMode = AppConfig::get().performanceMode;
    const bool touching = draggingPart == part || (touchFxPart == part && touchFxDown);
    const bool fineGlow = ! perfMode && fineMode >= 3
                          && (touching || partSlewing[(size_t) part]
                              || std::abs (partTargets[(size_t) part] - level) > 0.0015f);

    if (level > 0.001f)
    {
        const float levelX = r.getX() + level * r.getWidth();
        const float crest = juce::jmin (7.0f, r.getHeight() * 0.22f);
        const double speed = fineMode == 3 ? 1.0 : (fineMode == 4 ? 0.55 : 0.32);
        const double glowPhase = juce::Time::getMillisecondCounterHiRes() * 0.001 * 4.6 * speed;
        const float wave = fineGlow ? (float) std::sin (glowPhase) : 0.0f;
        const float wave2 = fineGlow ? (float) std::cos (glowPhase * 0.8) : 0.0f;
        const float amp = crest * (fineGlow ? (1.0f + 0.55f * wave) : 1.0f);
        const float skewA = 0.30f + (fineGlow ? 0.04f * wave2 : 0.0f);
        const float skewB = 0.30f - (fineGlow ? 0.04f * wave2 : 0.0f);

        juce::Path liquid;
        liquid.startNewSubPath (r.getX(), r.getBottom());
        liquid.lineTo (levelX, r.getBottom());
        liquid.cubicTo (levelX + amp * (1.0f + 0.15f * wave), r.getBottom() - r.getHeight() * skewA,
                        levelX - amp * (1.0f - 0.15f * wave), r.getY() + r.getHeight() * skewB,
                        levelX, r.getY());
        liquid.lineTo (r.getX(), r.getY());
        liquid.closeSubPath();

        juce::Graphics::ScopedSaveState state (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, radius);
        g.reduceClipRegion (clip);
        g.setColour (colour);
        g.fillPath (liquid);

        if (fineGlow)
        {
            const float pulse = 0.55f + 0.45f * (float) std::sin (glowPhase * 1.7f + 0.6f);
            g.setColour (colour.brighter (0.55f).withAlpha (0.24f + 0.34f * pulse));
            g.fillRoundedRectangle (levelX - 3.5f, r.getY() + 2.0f, 7.0f, r.getHeight() - 4.0f, 3.5f);
            g.setColour (juce::Colours::white.withAlpha (0.20f + 0.26f * pulse));
            g.fillRoundedRectangle (levelX - 9.0f, r.getY() + r.getHeight() * 0.24f,
                                    4.0f, r.getHeight() * 0.22f, 2.0f);
        }
    }

    if (! perfMode && fineMode >= 3 && touchFxPart == part)
    {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        const float cx = r.getX() + juce::jlimit (0.0f, r.getWidth(), touchFxX);
        const float cy = r.getY() + juce::jlimit (0.0f, r.getHeight(), touchFxY);
        const auto tc = colour.brighter (0.4f);

        auto drawTouch = [&g, cx, cy, &tc] (float touchRadius, float alpha)
        {
            if (alpha <= 0.01f || touchRadius <= 0.5f)
                return;

            g.setColour (tc.withAlpha (0.16f * alpha));
            g.fillEllipse (cx - touchRadius * 0.9f, cy - touchRadius * 0.9f, touchRadius * 1.8f, touchRadius * 1.8f);
            g.setColour (tc.withAlpha (0.82f * alpha));
            g.drawEllipse (cx - touchRadius, cy - touchRadius, touchRadius * 2.0f, touchRadius * 2.0f, 2.0f);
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

    g.setColour (fineGlow ? SCol::text : SCol::muted);
    g.setFont (uiFont (10.5f, true));
    g.drawText (juce::String (juce::roundToInt (level * 100.0f)) + "%",
                tank.getRight() + 10, tank.getY(), 46, tank.getHeight(),
                juce::Justification::centredLeft);
}

void RhythmView::mouseDown (const juce::MouseEvent& e)
{
    const int part = partAtPoint (e.getPosition());

    if (part < 0)
        return;

    draggingPart = part;
    const auto tank = partTanks[(size_t) part];
    const float level = (float) (e.getPosition().getX() - tank.getX())
                        / (float) juce::jmax (1, tank.getWidth());
    setPartLevel (part, level, true);

    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);

    if (fineMode >= 3 && ! AppConfig::get().performanceMode)
    {
        touchFxPart = part;
        touchFxDown = true;
        touchFxStartMs = juce::Time::getMillisecondCounterHiRes();
        touchFxX = (float) (e.getPosition().getX() - tank.getX());
        touchFxY = (float) (e.getPosition().getY() - tank.getY());
    }

    repaint();
}

void RhythmView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingPart < 0)
        return;

    const auto tank = partTanks[(size_t) draggingPart];
    const float level = (float) (e.getPosition().getX() - tank.getX())
                        / (float) juce::jmax (1, tank.getWidth());
    setPartLevel (draggingPart, level, true);

    if (touchFxPart == draggingPart)
    {
        touchFxX = (float) (e.getPosition().getX() - tank.getX());
        touchFxY = (float) (e.getPosition().getY() - tank.getY());
    }

    repaint();
}

void RhythmView::mouseUp (const juce::MouseEvent&)
{
    draggingPart = -1;

    if (touchFxPart >= 0)
    {
        touchFxDown = false;
        touchFxEndMs = juce::Time::getMillisecondCounterHiRes();
    }
}

void RhythmView::refresh()
{
    if (! stylesScanned)
        scanStyles();

    if (stylesLoaded)
        loadSelectedStyle();
    else
    {
        updateStyleControls();
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
    }

    resized();
    repaint();
}

void RhythmView::applyBpmFromControls (double newBpm)
{
    engine.setBpm (juce::jlimit (30.0, 300.0, newBpm));
    updateTransportControls();
    repaint();
}

void RhythmView::commitBpmEditor()
{
    const auto text = bpmEditor.getText().trim();
    const int value = text.getIntValue();

    if (text.isEmpty() || value < 30 || value > 300)
    {
        bpmEditor.setText (juce::String (juce::roundToInt (engine.getBpm())), false);
        return;
    }

    tapTimes.clear();
    lastTapMs = 0.0;
    applyBpmFromControls ((double) value);
}

void RhythmView::handleTapTempo()
{
    const double nowMs = juce::Time::getMillisecondCounterHiRes();

    if (lastTapMs > 0.0 && nowMs - lastTapMs > 2000.0)
        tapTimes.clear();

    lastTapMs = nowMs;
    tapTimes.push_back (nowMs);

    if (tapTimes.size() > 16)
        tapTimes.erase (tapTimes.begin());

    if (tapTimes.size() >= 2)
    {
        const int intervals = juce::jmin (4, (int) tapTimes.size() - 1);
        const double span = tapTimes.back() - tapTimes[(size_t) ((int) tapTimes.size() - 1 - intervals)];

        if (span > 50.0)
            engine.setBpm (std::round (60000.0 * intervals / span));
    }

    int required = 4;

    if (stylesLoaded)
        if (auto* style = engine.getRhythmStyle())
            required = juce::jlimit (2, 8, style->timeSigNum);

    if ((int) tapTimes.size() >= required)
    {
        if (tapTimes.size() >= 2)
        {
            const int intervals = required - 1;
            const double span = tapTimes.back() - tapTimes[tapTimes.size() - (size_t) required];

            if (span > 50.0)
                engine.setBpm (std::round (60000.0 * intervals / span));
        }

        if (! engine.isRhythmPlaying())
        {
            if (stylesLoaded && engine.getRhythmStyle() != nullptr)
            {
                engine.disarmRhythmSyncStart();
                engine.setRhythmPlaying (true);
                juce::Logger::writeToLog ("[surface] tap tempo: starting styles at "
                                          + juce::String (juce::roundToInt (engine.getBpm())) + " BPM");
            }
            else if (! stylesLoaded)
                engine.setMetronomeOn (true);
        }

        tapTimes.clear();
        lastTapMs = 0.0;
    }

    updateTransportControls();
    repaint();
}

void RhythmView::updateTransportControls()
{
    const bool playing = engine.isRhythmPlaying();
    const bool stopPending = engine.isRhythmStopPending();
    const bool metroOn = engine.isMetronomeOn();
    const int bpm = juce::roundToInt (engine.getBpm());
    const int current = engine.getRhythmCurrentSection();

    styleRhythmButton (loadStylesButton, stylesLoaded);
    loadStylesButton.setButtonText (stylesLoaded ? "Unload" : "Load");

    styleRhythmButton (refreshStyles, false);
    styleRhythmButton (addFolderButton, false);

    metronomeToggle.setButtonText (metroOn ? "Metronome: On" : "Metronome: Off");
    styleRhythmButton (metronomeToggle, metroOn);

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

    styleRhythmButton (tapButton, false);
    styleRhythmButton (bpmDown, false);
    styleRhythmButton (bpmUp, false);

    if (! bpmEditor.hasKeyboardFocus (true))
    {
        const auto bpmText = juce::String (bpm);

        if (bpmEditor.getText() != bpmText)
            bpmEditor.setText (bpmText, false);
    }

    if (std::abs (tempoSlider.getValue() - (double) bpm) > 0.01 && ! tempoSlider.isMouseButtonDown())
    {
        updatingBpm = true;
        tempoSlider.setValue ((double) bpm, juce::dontSendNotification);
        updatingBpm = false;
    }

    // ---- Styles enable state ----
    startButton.setEnabled (stylesLoaded);
    stopButton.setEnabled (stylesLoaded && playing);
    syncStartButton.setEnabled (stylesLoaded && ! playing);
    levelsToggle.setEnabled (stylesLoaded);

    if (stylesLoaded)
    {
        styleRhythmButton (startButton, ! playing && ! stopPending);
        styleRhythmButton (stopButton, playing || stopPending, true);
        styleRhythmButton (syncStartButton, engine.isRhythmSyncStartArmed());
        styleRhythmButton (levelsToggle, levelsOpen);
    }
    else
    {
        styleRhythmButtonDisabled (startButton);
        styleRhythmButtonDisabled (stopButton);
        styleRhythmButtonDisabled (syncStartButton);
        styleRhythmButtonDisabled (levelsToggle);
    }

    auto* style = stylesLoaded ? engine.getRhythmStyle() : nullptr;
    const int sectionCount = style != nullptr ? (int) style->sections.size() : 0;

    auto roleOf = [style, sectionCount] (int index) -> int
    {
        if (style != nullptr && juce::isPositiveAndBelow (index, sectionCount))
            return (int) style->sections[(size_t) index].role;

        return -1;
    };

    const int currentRole = roleOf (current);
    const bool currentIsFill = currentRole == (int) RhythmSectionRole::fill;

    if (currentRole == (int) RhythmSectionRole::main)
        lastMainIndex = current;
    else if (currentRole == (int) RhythmSectionRole::intro || currentRole == (int) RhythmSectionRole::ending)
        lastMainIndex = -1;

    int litMainIndex = -1;

    if (currentIsFill)
    {
        litMainIndex = lastMainIndex;

        if (litMainIndex < 0 && style != nullptr)
            litMainIndex = style->findSection (RhythmSectionRole::main, 0);
    }
    else if (currentRole == (int) RhythmSectionRole::main)
        litMainIndex = current;

    const int requested = (playing && stylesLoaded) ? engine.getRhythmRequestedSection() : -1;
    const int requestedRole = roleOf (requested);
    const bool pending = playing && requested >= 0 && requested != current;
    const int blinkPhase = (int) (juce::Time::getMillisecondCounterHiRes() / 130.0);
    const bool blinkOn = (blinkPhase % 2) == 0;

    auto styleGroup = [this, current, currentIsFill, litMainIndex, requested, pending, blinkOn]
                      (juce::OwnedArray<juce::TextButton>& buttons,
                       const std::array<int, 4>& indices, bool mainRow)
    {
        for (int i = 0; i < buttons.size() && i < 4; ++i)
        {
            if (! buttons[i]->isEnabled())
            {
                styleRhythmButtonDisabled (*buttons[i]);
                continue;
            }

            const int idx = indices[(size_t) i];

            if (pending && idx >= 0 && idx == requested)
            {
                styleRhythmButtonBlink (*buttons[i], blinkOn);
                continue;
            }

            bool on = false;

            if (mainRow)
                on = idx >= 0 && idx == litMainIndex;
            else
                on = idx >= 0 && idx == current && ! currentIsFill;

            styleRhythmButton (*buttons[i], on);
        }
    };

    styleGroup (introButtons, introSectionIndex, false);
    styleGroup (mainButtons, mainSectionIndex, true);
    styleGroup (endingButtons, endingSectionIndex, false);

    const bool pendingFill = pending && requestedRole == (int) RhythmSectionRole::fill;
    const bool fillBlink = currentIsFill || pendingFill;

    if (! stylesLoaded || fillSectionIndex < 0)
        styleRhythmButtonDisabled (fillButton);
    else if (fillBlink)
        styleRhythmButtonBlink (fillButton, blinkOn);
    else
        styleRhythmButton (fillButton, false);

    const bool blinkActive = pending || currentIsFill || pendingFill;

    if (blinkActive && blinkPhase != lastBlinkPhase)
    {
        lastBlinkPhase = blinkPhase;
        repaint();
    }
    else if (! blinkActive)
        lastBlinkPhase = -1;

    const bool syncArmed = engine.isRhythmSyncStartArmed();

    if (lastBpm != bpm || lastCurrentSection != current || lastPlaying != playing
        || lastMetronome != metroOn || lastStopPending != stopPending || lastSyncArmed != syncArmed)
    {
        lastBpm = bpm;
        lastCurrentSection = current;
        lastPlaying = playing;
        lastMetronome = metroOn;
        lastStopPending = stopPending;
        lastSyncArmed = syncArmed;
        repaint();
    }
}

void RhythmView::timerCallback()
{
    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const bool perfHidden = AppConfig::get().performanceMode && ! isVisible();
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
        }

        moved = true;
    }

    bool rippleActive = false;

    if (touchFxPart >= 0)
    {
        if (fineMode < 3 || AppConfig::get().performanceMode)
        {
            touchFxPart = -1;
            touchFxDown = false;
        }
        else if (! touchFxDown && nowMs - touchFxEndMs > 520.0)
        {
            touchFxPart = -1;
        }
        else
            rippleActive = true;
    }

    if (! perfHidden && isVisible() && (moved || rippleActive))
        repaint();

    // Performance Mode: while another tab is open, only keep audio-facing
    // slew/target work running; skip control-colour updates, repaints and logging.
    if (perfHidden)
        return;

    const bool wasPlaying = lastPlaying;
    const bool playingNow = engine.isRhythmPlaying();

    updateTransportControls();

    if (wasPlaying != playingNow && isVisible())
        repaint();

    if (debugRhythm && playingNow)
    {
        debugPeakMax = juce::jmax (debugPeakMax, engine.getRhythmOutputPeak());

        if (nowMs - lastRhythmDebugMs >= 1000.0)
        {
            lastRhythmDebugMs = nowMs;
            const int triggered = engine.getRhythmTriggeredNotes();
            juce::Logger::writeToLog ("[surface] rhythm debug: section="
                                      + juce::String (engine.getRhythmCurrentSection())
                                      + " voices=" + juce::String (engine.getRhythmActiveVoices())
                                      + " notes=" + juce::String (triggered - lastRhythmTriggered)
                                      + " peak=" + juce::String (debugPeakMax, 3));
            lastRhythmTriggered = triggered;
            debugPeakMax = 0.0f;
        }
    }
    else
        debugPeakMax = 0.0f;
}

//==============================================================================
// Import / management / file helpers

void RhythmView::showImportMenu()
{
    const int catIdx = categoryBox.getSelectedItemIndex();
    const auto currentCategory = juce::isPositiveAndBelow (catIdx, categories.size())
                                     ? categories[catIdx] : juce::String ("Imported");

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addItem (1, "Import file(s) to " + currentCategory + "...");
    menu.addItem (2, "Import file(s) to new category...");
    menu.addSeparator();
    menu.addItem (3, "Import folder as category...");
    menu.addSeparator();
    menu.addItem (4, "Manage / delete styles...");
    menu.addItem (5, "Manage custom metronome styles...");

    juce::Component::SafePointer<RhythmView> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&addFolderButton)
                            .withMinimumWidth (260),
                        [safe, currentCategory] (int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 1)
            safe->importFileChooser (currentCategory);
        else if (result == 2)
            safe->promptNewCategoryAndImport();
        else if (result == 3)
            safe->importFolderChooser();
        else if (result == 4)
            safe->showManageMenu();
        else if (result == 5)
            safe->showManageMetronomeStyles();
    });
}

void RhythmView::showManageMetronomeStyles()
{
    juce::PopupMenu root;
    root.setLookAndFeel (&getLookAndFeel());
    juce::StringArray customNames;

    for (const auto& name : engine.getMetronomeStyles())
    {
        if (engine.isBuiltInMetronomeStyle (name))
            continue;

        customNames.add (name);
        root.addItem (customNames.size(), name);
    }

    if (customNames.isEmpty())
    {
        root.addItem (1, "No custom metronome styles", true, false);
    }

    juce::Component::SafePointer<RhythmView> safe (this);
    root.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&addFolderButton)
                            .withMinimumWidth (240),
                        [safe, customNames] (int result)
    {
        if (safe == nullptr || result <= 0 || result > customNames.size())
            return;

        const auto target = customNames[result - 1];
        const auto message = "Delete the custom metronome style \"" + target
                             + "\" from Surface?\n\nYour original WAV files are not touched; only Surface's copy is removed.";

        if (! juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon,
                                                        "Delete metronome style", message, safe.getComponent(), nullptr))
            return;

        if (safe->engine.deleteMetronomeStyle (target))
            juce::Logger::writeToLog ("[surface] custom metronome style deleted: " + target);

        safe->updateTransportControls();
        safe->repaint();
    });
}

void RhythmView::showManageMenu()
{
    if (! stylesScanned)
        scanStyles();

    if (styleFiles.empty())
        return;

    juce::PopupMenu root;
    root.setLookAndFeel (&getLookAndFeel());
    std::vector<std::unique_ptr<juce::PopupMenu>> subMenus;
    std::vector<juce::File> menuFiles;

    for (int c = 0; c < categories.size(); ++c)
    {
        auto sub = std::make_unique<juce::PopupMenu>();
        sub->setLookAndFeel (&getLookAndFeel());
        bool any = false;

        for (int i = 0; i < (int) styleFiles.size(); ++i)
        {
            if (categoryForFile (styleFiles[(size_t) i]) == categories[c])
            {
                menuFiles.push_back (styleFiles[(size_t) i]);
                sub->addItem ((int) menuFiles.size(), displayStyleName (styleFiles[(size_t) i]));
                any = true;
            }
        }

        if (any)
        {
            root.addSubMenu (categories[c], *sub);
            subMenus.push_back (std::move (sub));
        }
    }

    juce::Component::SafePointer<RhythmView> safe (this);
    root.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (&addFolderButton)
                            .withMinimumWidth (240),
                        [safe, files = menuFiles] (int result)
    {
        if (safe == nullptr || result <= 0 || result > (int) files.size())
            return;

        const auto target = files[(size_t) (result - 1)];
        const auto message = "Delete \"" + displayStyleName (target)
                             + "\" from Surface's rhythm library?\n\nThe original file in JJazzLab or elsewhere is not touched.";

        if (! juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon,
                                                        "Delete style", message, safe.getComponent(), nullptr))
            return;

        target.deleteFile();

        const auto lib = safe->engine.getAppDir().getChildFile ("rhythms");
        auto parent = target.getParentDirectory();

        while (parent != lib && parent.isDirectory())
        {
            if (parent.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
            {
                const auto up = parent.getParentDirectory();
                parent.deleteRecursively();
                parent = up;
            }
            else
                break;
        }

        safe->currentStyleFileIndex = -1;
        safe->scanStyles();

        if (safe->stylesLoaded)
            safe->loadSelectedStyle();
    });
}

void RhythmView::importFileChooser (const juce::String& categoryName)
{
    const auto cleanCategory = sanitiseCategoryName (categoryName);

    if (cleanCategory.isEmpty())
        return;

    folderChooser = std::make_unique<juce::FileChooser> (
        "Choose Yamaha style files (.prs or .sty)", juce::File(), "*.prs;*.sty");

    juce::Component::SafePointer<RhythmView> safe (this);
    folderChooser->launchAsync (juce::FileBrowserComponent::openMode
                                    | juce::FileBrowserComponent::canSelectFiles
                                    | juce::FileBrowserComponent::canSelectMultipleItems,
                                [safe, cleanCategory] (const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;

        const auto files = chooser.getResults();

        if (files.isEmpty())
            return;

        const auto dest = safe->engine.getAppDir().getChildFile ("rhythms").getChildFile (cleanCategory);
        dest.createDirectory();
        juce::File firstCopied;

        for (const auto& file : files)
        {
            if (! file.existsAsFile() || ! isStyleExtension (file.getFileExtension()))
                continue;

            const auto target = dest.getChildFile (file.getFileName());

            if (target != file)
                file.copyFileTo (target);

            if (firstCopied == juce::File() && target.existsAsFile())
                firstCopied = target;
        }

        if (firstCopied != juce::File())
            safe->selectStyleFile (firstCopied);
        else
            safe->scanStyles();
    });
}

void RhythmView::promptNewCategoryAndImport()
{
    auto* window = new juce::AlertWindow ("New category",
                                          "Name the category for the imported style file(s):",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", "", "Category name");
    window->addButton ("Import files...", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<RhythmView> safe (this);
    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe, window] (int result)
        {
            if (safe == nullptr || result != 1)
                return;

            const auto clean = safe->sanitiseCategoryName (window->getTextEditorContents ("name"));

            if (clean.isNotEmpty())
                safe->importFileChooser (clean);
        }), true);
}

void RhythmView::importFolderChooser()
{
    folderChooser = std::make_unique<juce::FileChooser> (
        "Choose a folder of Yamaha style files (.prs / .sty)", juce::File(), "*");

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

        auto category = safe->sanitiseCategoryName (folder.getFileName());

        if (category.isEmpty())
            category = "Imported";

        const auto dest = safe->engine.getAppDir().getChildFile ("rhythms").getChildFile (category);
        copyStylesRecursively (folder, dest);

        juce::Array<juce::File> copied;
        dest.findChildFiles (copied, juce::File::findFiles, true, "*");
        std::sort (copied.begin(), copied.end(), [] (const juce::File& a, const juce::File& b)
        {
            return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
        });

        for (const auto& f : copied)
            if (isStyleExtension (f.getFileExtension()))
            {
                safe->selectStyleFile (f);
                return;
            }

        safe->scanStyles();
    });
}


//==============================================================================
// Surface link (Android Rhythm panel)

void RhythmView::ensureLibraryScanned()
{
    if (! stylesScanned)
        scanStyles();
}

juce::String RhythmView::buildLinkStateJson() const
{
    const bool loaded = stylesLoaded && engine.areRhythmKitsLoaded();
    const auto* style = loaded ? engine.getRhythmStyle() : nullptr;
    const bool playing = loaded && engine.isRhythmPlaying();
    const int current = loaded ? engine.getRhythmCurrentSection() : -1;
    const int requested = playing ? engine.getRhythmRequestedSection() : -1;

    juce::DynamicObject::Ptr o (new juce::DynamicObject());
    o->setProperty ("type", "rhythm");
    o->setProperty ("loaded", loaded);
    o->setProperty ("playing", playing);
    o->setProperty ("stopPending", loaded && engine.isRhythmStopPending());
    o->setProperty ("syncArmed", engine.isRhythmSyncStartArmed());
    o->setProperty ("bpm", engine.getBpm());
    o->setProperty ("timeSigNum", style != nullptr ? style->timeSigNum : 4);
    o->setProperty ("timeSigDen", style != nullptr ? style->timeSigDen : 4);
    o->setProperty ("current", current);

    int litMain = -1;
    const int mainA = style != nullptr ? style->findSection (RhythmSectionRole::main, 0) : -1;

    if (style != nullptr && juce::isPositiveAndBelow (current, (int) style->sections.size()))
    {
        const auto role = style->sections[(size_t) current].role;

        if (role == RhythmSectionRole::main)
            litMain = current;
        else if (role == RhythmSectionRole::fill)
        {
            litMain = lastMainIndex >= 0 ? lastMainIndex : mainA;
            if (litMain >= 0 && juce::isPositiveAndBelow (litMain, (int) style->sections.size())
                && style->sections[(size_t) litMain].role != RhythmSectionRole::main)
                litMain = mainA;
        }
    }

    o->setProperty ("litMain", litMain);

    int fillIndex = -1;
    if (style != nullptr)
        for (int i = 0; i < (int) style->sections.size(); ++i)
            if (style->sections[(size_t) i].role == RhythmSectionRole::fill
                && ! style->sections[(size_t) i].notes.empty())
            {
                fillIndex = i;
                break;
            }

    o->setProperty ("fill", fillIndex);

    juce::Array<juce::var> sections;
    const RhythmSectionRole roles[] { RhythmSectionRole::intro, RhythmSectionRole::main, RhythmSectionRole::ending };

    for (const auto role : roles)
    {
        for (int letter = 0; letter < 4; ++letter)
        {
            juce::DynamicObject::Ptr section (new juce::DynamicObject());
            const int idx = style != nullptr ? style->findSection (role, letter) : -1;
            const bool ok = style != nullptr && juce::isPositiveAndBelow (idx, (int) style->sections.size())
                            && ! style->sections[(size_t) idx].notes.empty();
            section->setProperty ("i", ok ? idx : -1);
            section->setProperty ("ok", ok);
            sections.add (juce::var (section.get()));
        }
    }

    o->setProperty ("sections", sections);

    juce::Array<juce::var> parts;

    for (int i = 0; i < numRhythmParts; ++i)
    {
        juce::DynamicObject::Ptr part (new juce::DynamicObject());
        part->setProperty ("i", i);
        part->setProperty ("name", juce::String (rhythmPartName (i)));
        part->setProperty ("enabled", engine.isRhythmPartEnabled (i));
        part->setProperty ("available", style != nullptr && style->hasPart (i));
        part->setProperty ("level", rhythmLevelForGain (engine.getRhythmPartGain (i)));
        parts.add (juce::var (part.get()));
    }

    o->setProperty ("parts", parts);

    const int reverb = juce::jlimit (0, juce::jmax (0, RhythmPlayer::numReverbPresets() - 1),
                                     AppConfig::get().rhythmReverbPreset);
    o->setProperty ("reverb", reverb);

    juce::Array<juce::var> reverbPresets;
    for (const auto& name : RhythmPlayer::getReverbPresetNames())
        reverbPresets.add (name);
    o->setProperty ("reverbPresets", reverbPresets);

    const bool validStyleIndex = juce::isPositiveAndBelow (currentStyleFileIndex, (int) styleFiles.size());
    const auto styleFile = validStyleIndex ? styleFiles[(size_t) currentStyleFileIndex] : juce::File();
    o->setProperty ("styleIndex", validStyleIndex ? currentStyleFileIndex : -1);
    o->setProperty ("styleName", validStyleIndex ? displayStyleName (styleFile)
                                                 : (style != nullptr ? style->name : juce::String()));
    o->setProperty ("category", validStyleIndex ? categoryForFile (styleFile) : juce::String());
    o->setProperty ("libraryRev", libraryRevision);

    return juce::JSON::toString (juce::var (o.get()), true);
}

juce::String RhythmView::buildLinkLibraryJson() const
{
    juce::DynamicObject::Ptr o (new juce::DynamicObject());
    o->setProperty ("type", "rhythmLibrary");
    o->setProperty ("rev", libraryRevision);

    juce::Array<juce::var> cats;
    for (const auto& c : categories)
        cats.add (c);
    o->setProperty ("categories", cats);

    juce::Array<juce::var> styles;

    for (int i = 0; i < (int) styleFiles.size(); ++i)
    {
        juce::DynamicObject::Ptr style (new juce::DynamicObject());
        style->setProperty ("i", i);
        style->setProperty ("n", displayStyleName (styleFiles[(size_t) i]));
        style->setProperty ("c", categoryForFile (styleFiles[(size_t) i]));
        styles.add (juce::var (style.get()));
    }

    o->setProperty ("styles", styles);
    return juce::JSON::toString (juce::var (o.get()), true);
}

void RhythmView::selectStyleIndex (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) styleFiles.size()))
        return;

    currentStyleFileIndex = index;
    const auto cat = categoryForFile (styleFiles[(size_t) index]);
    int catIndex = 0;

    for (int c = 0; c < categories.size(); ++c)
        if (categories[c] == cat)
        {
            catIndex = c;
            break;
        }

    updatingControls = true;
    if (searchBox.getText().isNotEmpty())
        searchBox.clear();

    if (categories.size() > 0)
        categoryBox.setSelectedItemIndex (catIndex, juce::dontSendNotification);

    updatingControls = false;
    rebuildStyleList (true);

    if (stylesLoaded)
        loadSelectedStyle();
    else
    {
        updateStyleControls();
        rebuildSectionButtons();
        updatePartButtons();
        updateTransportControls();
        repaint();
    }
}

void RhythmView::handleLinkAction (const juce::String& jsonLine)
{
    auto parsed = juce::JSON::parse (jsonLine);

    if (! parsed.isObject())
        return;

    const auto action = parsed.getProperty ("action", {}).toString();

    if (action == "play")
    {
        if (stylesLoaded && engine.getRhythmStyle() != nullptr)
        {
            engine.disarmRhythmSyncStart();
            engine.setRhythmPlaying (true);
        }
    }
    else if (action == "stop")
    {
        if (stylesLoaded && engine.isRhythmPlaying())
            engine.requestRhythmStop();
    }
    else if (action == "section")
    {
        const int idx = (int) parsed.getProperty ("index", -1);
        auto* style = stylesLoaded ? engine.getRhythmStyle() : nullptr;

        if (style != nullptr && juce::isPositiveAndBelow (idx, (int) style->sections.size())
            && ! style->sections[(size_t) idx].notes.empty())
            engine.requestRhythmSection (idx, false);
    }
    else if (action == "fill")
    {
        auto* style = stylesLoaded ? engine.getRhythmStyle() : nullptr;

        if (style != nullptr)
        {
            int mainLetter = 0;
            const int cur = engine.getRhythmCurrentSection();

            if (juce::isPositiveAndBelow (cur, (int) style->sections.size())
                && style->sections[(size_t) cur].role == RhythmSectionRole::main)
                mainLetter = style->sections[(size_t) cur].letter;

            const int fill = style->findFirstFill (mainLetter);

            if (fill >= 0)
                engine.requestRhythmSection (fill, true);
        }
    }
    else if (action == "sync")
    {
        const bool arm = (bool) parsed.getProperty ("armed", false);

        if (arm && stylesLoaded && ! engine.isRhythmPlaying() && engine.getRhythmStyle() != nullptr)
            engine.armRhythmSyncStart();
        else
            engine.disarmRhythmSyncStart();
    }
    else if (action == "bpm")
    {
        const double bpm = (double) parsed.getProperty ("bpm", 120.0);
        engine.setBpm (juce::jlimit (30.0, 300.0, bpm));
        tapTimes.clear();
        lastTapMs = 0.0;
    }
    else if (action == "tap")
    {
        handleTapTempo();
        return;
    }
    else if (action == "reverb")
    {
        const int preset = juce::jlimit (0, juce::jmax (0, RhythmPlayer::numReverbPresets() - 1),
                                         (int) parsed.getProperty ("preset", 0));
        AppConfig::get().rhythmReverbPreset = preset;
        AppConfig::get().save();
        engine.setRhythmReverbPreset (preset);
        reverbBox.setSelectedItemIndex (preset, juce::dontSendNotification);
    }
    else if (action == "partLevel")
    {
        const int part = (int) parsed.getProperty ("part", -1);

        if (juce::isPositiveAndBelow (part, numRhythmParts))
        {
            const float level = juce::jlimit (0.0f, 1.0f, (float) (double) parsed.getProperty ("level", 0.75));
            partLevels[(size_t) part] = level;
            partTargets[(size_t) part] = level;
            partSlewing[(size_t) part] = false;
            engine.setRhythmPartGain (part, rhythmGainForLevel (level));
            updatePartButtons();
        }
    }
    else if (action == "partEnabled")
    {
        const int part = (int) parsed.getProperty ("part", -1);

        if (juce::isPositiveAndBelow (part, numRhythmParts))
        {
            engine.setRhythmPartEnabled (part, (bool) parsed.getProperty ("enabled", true));
            updatePartButtons();
        }
    }
    else if (action == "loadStyles")
    {
        if (! stylesLoaded)
            loadStyles();

        return;
    }
    else if (action == "unloadStyles")
    {
        if (stylesLoaded)
            unloadStyles();

        return;
    }
    else if (action == "style")
    {
        ensureLibraryScanned();
        selectStyleIndex ((int) parsed.getProperty ("index", -1));
        return;
    }
    else if (action == "refresh")
    {
        scanStyles();

        if (stylesLoaded)
            loadSelectedStyle();
        else
        {
            updateStyleControls();
            rebuildSectionButtons();
            updatePartButtons();
            updateTransportControls();
            repaint();
        }

        return;
    }
    else if (action == "library")
    {
        return;
    }

    updateTransportControls();
    repaint();
}

} // namespace surface
