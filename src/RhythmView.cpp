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
    const auto bg = active ? (danger ? SCol::danger : SCol::primary) : SCol::secondary;
    const auto fg = active ? juce::Colours::white : SCol::text;
    button.setAlpha (1.0f);
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::buttonOnColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
}

void styleRhythmButtonDisabled (juce::TextButton& button)
{
    const auto bg = SCol::secondary.withMultipliedAlpha (0.55f);
    const auto fg = SCol::muted;
    button.setAlpha (1.0f);
    button.setColour (juce::TextButton::buttonColourId, bg);
    button.setColour (juce::TextButton::buttonOnColourId, bg);
    button.setColour (juce::TextButton::textColourOffId, fg);
    button.setColour (juce::TextButton::textColourOnId, fg);
}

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
    debugRhythm = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_DEBUG", {}) == "1";
    lastPlaying = engine.isRhythmPlaying();
    lastMetronome = engine.isMetronomeOn();
    lastBpm = juce::roundToInt (engine.getBpm());
    lastCurrentSection = engine.getRhythmCurrentSection();

    for (int i = 0; i < numRhythmParts; ++i)
        engine.setRhythmPartGain (i, gainForLevel (partLevels[(size_t) i]));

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
            loadSelectedStyle();
        else
        {
            updatePartButtons();
            updateTransportControls();
            repaint();
        }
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
                loadSelectedStyle();
            }
        }
    };
    addAndMakeVisible (styleBox);

    searchBox.setMultiLine (false);
    searchBox.setReturnKeyStartsNewLine (false);
    searchBox.setIndents (8, 6);
    searchBox.setFont (uiFont (13.0f));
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
            loadSelectedStyle();
        else
            repaint();
    };
    searchBox.onReturnKey = [this]
    {
        searchBox.giveAwayKeyboardFocus();
    };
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
        loadSelectedStyle();
    };
    addAndMakeVisible (refreshStyles);

    styleRhythmButton (addFolderButton, false);
    addFolderButton.setTooltip ("Import .prs/.sty files or a folder into the Surface rhythm library");
    addFolderButton.onClick = [this]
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

        juce::Component::SafePointer<RhythmView> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetComponent (&addFolderButton)
                                .withMinimumWidth (240),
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
        });
    };
    addAndMakeVisible (addFolderButton);

    styleRhythmButton (playButton, true);
    playButton.setTooltip ("Start or stop the rhythm; Stop also pauses the metronome");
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

            if (engine.getRhythmStyle() != nullptr)
                engine.setRhythmPlaying (true);
        }
        else
        {
            engine.setRhythmPlaying (false);
            engine.setMetronomeOn (false);
        }

        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (playButton);

    styleRhythmButton (bpmDown, false);
    bpmDown.setTooltip ("Decrease tempo");
    bpmDown.onClick = [this]
    {
        engine.setBpm (juce::jlimit (30.0, 300.0, std::round (engine.getBpm()) - 1.0));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (bpmDown);

    styleRhythmButton (bpmUp, false);
    bpmUp.setTooltip ("Increase tempo");
    bpmUp.onClick = [this]
    {
        engine.setBpm (juce::jlimit (30.0, 300.0, std::round (engine.getBpm()) + 1.0));
        updateTransportControls();
        repaint();
    };
    addAndMakeVisible (bpmUp);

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

    styleRhythmButton (levelsToggle, levelsOpen);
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
        styleRhythmButton (b, false);
        b.onClick = [this, role, letter]
        {
            if (auto* style = engine.getRhythmStyle())
            {
                const int idx = style->findSection (role, letter);

                if (idx >= 0)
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

    styleRhythmButton (fillButton, false);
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
            updateTransportControls();
            repaint();
        }
    };
    addAndMakeVisible (fillButton);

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
    L.cardW = juce::jmax (240, W - 32);
    L.cardH = juce::jmax (260, H - 24);
    L.left = L.cardX + 24;
    L.right = L.cardX + L.cardW - 24;
    L.innerW = juce::jmax (120, L.right - L.left);
    const int gap = 8;

    if (! L.compact)
    {
        L.title = { L.left, 18, 62, 30 };
        L.categoryLabel = { L.title.getRight() + 2, 18, 54, 30 };
        L.category = { L.categoryLabel.getRight() + 2, 18, 138, 30 };
        L.styleLabel = { L.category.getRight() + 8, 18, 32, 30 };

        const int importW = 118;
        const int refreshW = 82;
        const int searchW = 190;
        L.importer = { L.right - importW, 18, importW, 30 };
        L.refresh = { L.importer.getX() - gap - refreshW, 18, refreshW, 30 };
        L.search = { L.refresh.getX() - gap - searchW, 18, searchW, 30 };
        const int styleX = L.styleLabel.getRight() + 2;
        L.style = { styleX, 18, juce::jmax (110, L.search.getX() - gap - styleX), 30 };
        L.transportY = 66;
    }
    else
    {
        L.title = { L.left, 16, 60, 30 };
        L.categoryLabel = { L.title.getRight() + 2, 16, 52, 30 };
        L.category = { L.categoryLabel.getRight() + 2, 16, 122, 30 };
        L.styleLabel = { L.category.getRight() + 6, 16, 30, 30 };
        const int styleX = L.styleLabel.getRight() + 2;
        L.style = { styleX, 16, juce::jmax (100, L.right - styleX), 30 };

        const int row2 = 54;
        const int importW = 102;
        const int refreshW = 74;
        L.importer = { L.right - importW, row2, importW, 30 };
        L.refresh = { L.importer.getX() - gap - refreshW, row2, refreshW, 30 };
        const int searchW = juce::jmax (80, L.refresh.getX() - gap - L.left);
        L.search = { L.left, row2, searchW, 30 };
        L.transportY = 94;
    }

    {
        int x = L.left;
        const int ty = L.transportY;
        L.play = { x, ty, 92, 34 };
        x += 92 + 8;
        L.bpmMinus = { x, ty, 34, 34 };
        x += 34 + 4;
        L.bpmText = { x, ty, 74, 34 };
        x += 74 + 4;
        L.bpmPlus = { x, ty, 34, 34 };
        x += 34 + 8;
        L.metroToggle = { x, ty, 148, 34 };
        x += 148 + 8;
        L.metroStyle = { x, ty, juce::jmin (224, juce::jmax (100, L.right - x)), 34 };
        L.metroCaption = { L.metroStyle.getX(), ty - 14, L.metroStyle.getWidth(), 12 };
    }

    L.presetY = L.transportY + 46;
    {
        const int levelsW = 106;
        L.levelsToggle = { L.right - levelsW, L.presetY, levelsW, 32 };
    }

    L.sectionH = 36;
    const int sectionsTop = L.presetY + 46;
    L.introY = sectionsTop;
    L.mainY = sectionsTop + 42;
    L.endingY = sectionsTop + 84;
    L.sectionsBottom = L.endingY + L.sectionH;
    {
        const int fillW = 92;
        L.fill = { L.right - fillW, L.mainY, fillW, L.sectionH };
    }

    const int areaTop = L.sectionsBottom + 12;
    const int areaBottom = L.cardY + L.cardH - 16;
    const int areaH = juce::jmax (60, areaBottom - areaTop);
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
                             || ch == '.' && out.isEmpty();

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
    loadSelectedStyle();
    repaint();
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

void RhythmView::scanStyles()
{
    const bool trace = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_TRACE", {}) == "1";
    auto tr = [trace] (const juce::String& s) { if (trace) juce::Logger::writeToLog ("[surface] rhythm ui trace: " + s); };
    tr ("scan start");
    stylesScanned = true;
    ensureRhythmLibrary();
    tr ("library ready");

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

    tr ("categories " + juce::String (categories.size()));

    // Keep the currently loaded style if it is still in the library, else use
    // the last style remembered in the settings, else the first available file.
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
    tr ("category box populated");

    rebuildStyleList (false);
    tr ("style list rebuilt current=" + juce::String (currentStyleFileIndex));

    if (desiredIndex >= 0 && currentStyleFileIndex != desiredIndex)
    {
        // rebuildStyleList picks the first entry when the remembered style is
        // hidden by a non-empty search; keep the search result selection then.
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

    tr ("scan style selection done");
    rebuildSectionButtons();
    tr ("section buttons rebuilt");
    updateTransportControls();
    tr ("transport updated");
    repaint();
    tr ("scan done");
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
        styleBox.setTextWhenNothingSelected (search.isNotEmpty() ? "No matching styles" : "No styles - import a folder");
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

void RhythmView::rebuildSectionButtons()
{
    introSectionIndex.fill (-1);
    mainSectionIndex.fill (-1);
    endingSectionIndex.fill (-1);
    fillSectionIndex = -1;

    auto* style = engine.getRhythmStyle();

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

        fillButton.setEnabled (fillSectionIndex >= 0);

        if (fillSectionIndex >= 0)
            styleRhythmButton (fillButton, false);
        else
            styleRhythmButtonDisabled (fillButton);
    }
    else
    {
        for (int i = 0; i < 4; ++i)
        {
            if (auto* b = introButtons[i]) configureButton (b, -1);
            if (auto* b = mainButtons[i]) configureButton (b, -1);
            if (auto* b = endingButtons[i]) configureButton (b, -1);
        }

        fillButton.setEnabled (false);
        styleRhythmButtonDisabled (fillButton);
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

void RhythmView::updatePartButtons()
{
    auto* style = engine.getRhythmStyle();

    for (int part = 0; part < numRhythmParts; ++part)
    {
        auto* b = partButtons[part];

        if (b == nullptr)
            continue;

        const bool on = engine.isRhythmPartEnabled (part);
        const bool hasNotes = style != nullptr && style->hasPart (part);
        const bool usable = levelsOpen && hasNotes;
        b->setVisible (levelsOpen);
        b->setEnabled (usable);

        if (usable)
            styleRhythmButton (*b, on);
        else
            styleRhythmButtonDisabled (*b);
    }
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
    const Layout L = computeLayout();
    const int gap = 8;

    categoryBox.setBounds (L.category);
    styleBox.setBounds (L.style);
    searchBox.setBounds (L.search);
    refreshStyles.setBounds (L.refresh);
    addFolderButton.setBounds (L.importer);
    playButton.setBounds (L.play);
    bpmDown.setBounds (L.bpmMinus);
    bpmUp.setBounds (L.bpmPlus);
    metronomeToggle.setBounds (L.metroToggle);
    metroStyleBox.setBounds (L.metroStyle);
    levelsToggle.setBounds (L.levelsToggle);

    auto placeFour = [&] (juce::OwnedArray<juce::TextButton>& buttons, int rowY)
    {
        const int bw = juce::jmax (60, (L.innerW - gap * 3) / 4);

        for (int i = 0; i < 4 && i < buttons.size(); ++i)
            buttons[i]->setBounds (L.left + i * (bw + gap), rowY,
                                   i == 3 ? L.innerW - 3 * (bw + gap) : bw, L.sectionH);
    };

    placeFour (introButtons, L.introY);
    placeFour (endingButtons, L.endingY);

    {
        const int fillW = L.fill.getWidth();
        const int mainW = juce::jmax (160, L.innerW - fillW - gap);
        const int mw = juce::jmax (50, (mainW - gap * 3) / 4);

        for (int i = 0; i < 4 && i < mainButtons.size(); ++i)
            mainButtons[i]->setBounds (L.left + i * (mw + gap), L.mainY,
                                       i == 3 ? mainW - 3 * (mw + gap) : mw, L.sectionH);

        fillButton.setBounds (L.right - fillW, L.mainY, fillW, L.sectionH);
    }

    if (levelsOpen)
    {
        const int btnH = 28;
        const int tankH = juce::jlimit (70, 188, L.faderArea.getHeight() - 64);
        const int blockH = 18 + tankH + 6 + btnH;
        const int blockTop = L.faderArea.getY() + juce::jmax (0, (L.faderArea.getHeight() - blockH) / 2);
        const int colW = juce::jlimit (180, 280, L.innerW / numRhythmParts);
        const int totalW = colW * numRhythmParts;
        const int startX = L.left + juce::jmax (0, (L.innerW - totalW) / 2);

        for (int i = 0; i < numRhythmParts; ++i)
        {
            const int centerX = startX + i * colW + colW / 2;
            const int tankW = juce::jlimit (44, 64, colW - 60);
            const int btnW = juce::jmin (124, colW - 10);
            const auto tank = juce::Rectangle<int> (centerX - tankW / 2, blockTop + 18, tankW, tankH);
            partTanks[(size_t) i] = tank;

            if (auto* b = partButtons[i])
                b->setBounds (centerX - btnW / 2, tank.getBottom() + 6, btnW, btnH);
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
    const bool trace = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_TRACE", {}) == "1";
    if (trace) juce::Logger::writeToLog ("[surface] rhythm ui trace: paint start");
    g.fillAll (SCol::bg);

    const Layout L = computeLayout();
    const auto card = juce::Rectangle<float> ((float) L.cardX, (float) L.cardY,
                                              (float) L.cardW, (float) L.cardH);
    drawCardShadow (g, card, 10.0f);
    g.setColour (SCol::panel);
    g.fillRoundedRectangle (card, 10.0f);

    g.setColour (SCol::text);
    g.setFont (uiFont (16.0f, true));
    g.drawText ("Rhythm", L.title, juce::Justification::centredLeft);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawText ("Category", L.categoryLabel, juce::Justification::centredLeft);
    g.drawText ("Style", L.styleLabel, juce::Justification::centredLeft);
    g.drawText ("Metronome style", L.metroCaption, juce::Justification::centredLeft);

    g.setColour (SCol::text);
    g.setFont (uiFont (14.0f, true));
    g.drawText (juce::String (juce::roundToInt (engine.getBpm())) + " BPM",
                L.bpmText, juce::Justification::centred);

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.5f));
    g.drawText ("Drum kit only  -  stereo drums and percussion from the style",
                L.left, L.presetY, juce::jmax (120, L.innerW - 118), 32,
                juce::Justification::centredLeft);

    if (! levelsOpen)
    {
        drawStylePanel (g);
    }
    else
    {
        for (int i = 0; i < numRhythmParts; ++i)
            drawPartFader (g, i);
    }

    if (trace) juce::Logger::writeToLog ("[surface] rhythm ui trace: paint end");
}

void RhythmView::drawStylePanel (juce::Graphics& g) const
{
    const Layout L = computeLayout();
    const auto area = L.infoArea;

    if (area.getHeight() < 60)
        return;

    g.setColour (SCol::bg.withAlpha (0.7f));
    g.fillRoundedRectangle (area.toFloat(), 8.0f);

    auto* style = engine.getRhythmStyle();
    const int pad = 18;
    const int x = area.getX() + pad;
    const int w = area.getWidth() - pad * 2;
    int y = area.getY() + 16;

    if (style == nullptr)
    {
        g.setColour (SCol::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText ("No style selected", x, y, w, 22, juce::Justification::centredLeft);
        y += 30;
        g.setColour (SCol::muted);
        g.setFont (uiFont (12.0f));
        g.drawFittedText ("Choose a category and then a style above. Use Search to find a beat by name across "
                          "every category, or Import folder... to add more Yamaha .prs styles to your library.",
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
    drawInfoRow ("Enabled", "The two part buttons below the faders mute or unmute Drums or Percussion live.");

    g.setColour (SCol::muted);
    g.setFont (uiFont (11.0f));
    g.drawFittedText ("Levels opens the Drums and Percussion faders. Search filters styles across all categories. "
                      "Space toggles the metronome, or pauses both rhythm and metronome while playing.",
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
    const float radiusTop = juce::jmin (5.0f, r.getWidth() * 0.25f);
    const float radiusBottom = juce::jmin (16.0f, r.getWidth() * 0.5f);

    juce::Path tankShape;
    tankShape.startNewSubPath (r.getX() + radiusTop, r.getY());
    tankShape.lineTo (r.getRight() - radiusTop, r.getY());
    tankShape.quadraticTo (r.getRight(), r.getY(), r.getRight(), r.getY() + radiusTop);
    tankShape.lineTo (r.getRight(), r.getBottom() - radiusBottom);
    tankShape.quadraticTo (r.getRight(), r.getBottom(), r.getRight() - radiusBottom, r.getBottom());
    tankShape.lineTo (r.getX() + radiusBottom, r.getBottom());
    tankShape.quadraticTo (r.getX(), r.getBottom(), r.getX(), r.getBottom() - radiusBottom);
    tankShape.lineTo (r.getX(), r.getY() + radiusTop);
    tankShape.quadraticTo (r.getX(), r.getY(), r.getX() + radiusTop, r.getY());
    tankShape.closeSubPath();

    g.setColour (SCol::secondary);
    g.fillPath (tankShape);

    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);
    const bool touching = draggingPart == part || (touchFxPart == part && touchFxDown);
    const bool fineGlow = fineMode >= 3 && (touching || partSlewing[(size_t) part]
                                            || std::abs (partTargets[(size_t) part] - level) > 0.0015f);

    if (level > 0.001f)
    {
        const float levelY = r.getBottom() - level * r.getHeight();
        const float crest = juce::jmin (6.0f, r.getWidth() * 0.12f);
        const double speed = fineMode == 3 ? 1.0 : (fineMode == 4 ? 0.55 : 0.32);
        const double glowPhase = juce::Time::getMillisecondCounterHiRes() * 0.001 * 4.6 * speed;
        const float wave = fineGlow ? (float) std::sin (glowPhase) : 0.0f;
        const float wave2 = fineGlow ? (float) std::cos (glowPhase * 0.8) : 0.0f;
        const float amp = crest * (fineGlow ? (1.0f + 0.55f * wave) : 1.0f);
        const float skewA = 0.30f + (fineGlow ? 0.04f * wave2 : 0.0f);
        const float skewB = 0.30f - (fineGlow ? 0.04f * wave2 : 0.0f);

        juce::Path liquid;
        liquid.startNewSubPath (r.getX(), r.getBottom());
        liquid.lineTo (r.getRight(), r.getBottom());
        liquid.lineTo (r.getRight(), levelY);
        liquid.cubicTo (r.getRight() - r.getWidth() * skewA, levelY - amp * (1.0f + 0.15f * wave),
                        r.getX() + r.getWidth() * skewB, levelY - amp * (1.0f - 0.15f * wave),
                        r.getX(), levelY);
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
            g.fillRoundedRectangle (r.getX() + 1.0f, levelY - 3.0f, r.getWidth() - 2.0f, 7.0f, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.20f + 0.26f * pulse));
            g.fillRoundedRectangle (r.getX() + r.getWidth() * 0.24f, levelY + 2.0f,
                                    r.getWidth() * 0.22f, 2.0f, 1.0f);
        }
    }

    if (fineMode >= 3 && touchFxPart == part)
    {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        const float cx = r.getX() + juce::jlimit (0.0f, r.getWidth(), touchFxX);
        const float cy = r.getY() + juce::jlimit (0.0f, r.getHeight(), touchFxY);
        const auto tc = colour.brighter (0.4f);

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

    g.setColour (fineGlow ? SCol::text : SCol::muted);
    g.setFont (uiFont (10.5f, true));
    g.drawText (juce::String (juce::roundToInt (level * 100.0f)) + "%",
                tank.getX() - 6, tank.getY() - 16, tank.getWidth() + 12, 14,
                juce::Justification::centred);
}

void RhythmView::mouseDown (const juce::MouseEvent& e)
{
    const int part = partAtPoint (e.getPosition());

    if (part < 0)
        return;

    draggingPart = part;
    const auto tank = partTanks[(size_t) part];
    const float level = 1.0f - (float) (e.getPosition().getY() - tank.getY())
                                  / (float) juce::jmax (1, tank.getHeight());
    setPartLevel (part, level, true);

    const int fineMode = juce::jlimit (0, 5, AppConfig::get().fineFaders);

    if (fineMode >= 3)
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
    const float level = 1.0f - (float) (e.getPosition().getY() - tank.getY())
                                  / (float) juce::jmax (1, tank.getHeight());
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
    const bool trace = juce::SystemStats::getEnvironmentVariable ("SURFACE_RHYTHM_TRACE", {}) == "1";
    auto tr = [trace] (const juce::String& s) { if (trace) juce::Logger::writeToLog ("[surface] rhythm ui trace: " + s); };
    tr ("refresh start");
    if (! stylesScanned)
    {
        scanStyles();
        loadSelectedStyle();
    }

    tr ("refresh after scan");
    rebuildSectionButtons();
    updatePartButtons();
    tr ("refresh parts");
    updateTransportControls();
    tr ("refresh transport");
    resized();
    tr ("refresh resized");
    repaint();
    tr ("refresh done");
}

void RhythmView::updateTransportControls()
{
    const bool playing = engine.isRhythmPlaying();
    const bool metroOn = engine.isMetronomeOn();
    const int bpm = juce::roundToInt (engine.getBpm());
    const int current = engine.getRhythmCurrentSection();

    styleRhythmButton (refreshStyles, false);
    styleRhythmButton (addFolderButton, false);
    playButton.setButtonText (playing ? "Stop" : "Play");
    styleRhythmButton (playButton, true, playing);
    styleRhythmButton (bpmDown, false);
    styleRhythmButton (bpmUp, false);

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

    styleRhythmButton (levelsToggle, levelsOpen);

    auto* style = engine.getRhythmStyle();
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

    const int requested = playing ? engine.getRhythmRequestedSection() : -1;
    const int requestedRole = roleOf (requested);
    const bool pending = playing && requested >= 0 && requested != current;
    const int blinkPhase = (int) (juce::Time::getMillisecondCounterHiRes() / 350.0);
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
            bool on = false;

            if (mainRow)
                on = idx >= 0 && idx == litMainIndex;
            else
                on = idx >= 0 && idx == current && ! currentIsFill;

            if (pending && idx >= 0 && idx == requested)
                on = blinkOn;

            styleRhythmButton (*buttons[i], on);
        }
    };

    styleGroup (introButtons, introSectionIndex, false);
    styleGroup (mainButtons, mainSectionIndex, true);
    styleGroup (endingButtons, endingSectionIndex, false);

    const bool pendingFill = pending && requestedRole == (int) RhythmSectionRole::fill;
    const bool fillBlink = currentIsFill || pendingFill;

    if (fillButton.isEnabled())
        styleRhythmButton (fillButton, fillBlink ? blinkOn : false);
    else
        styleRhythmButtonDisabled (fillButton);

    const bool blinkActive = pending || currentIsFill || pendingFill;

    if (blinkActive && blinkPhase != lastBlinkPhase)
    {
        lastBlinkPhase = blinkPhase;
        repaint();
    }
    else if (! blinkActive)
    {
        lastBlinkPhase = -1;
    }

    if (lastBpm != bpm || lastCurrentSection != current || lastPlaying != playing
        || lastMetronome != metroOn)
    {
        lastBpm = bpm;
        lastCurrentSection = current;
        lastPlaying = playing;
        lastMetronome = metroOn;
        repaint();
    }
}

void RhythmView::timerCallback()
{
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
        if (fineMode < 3)
        {
            touchFxPart = -1;
            touchFxDown = false;
        }
        else if (! touchFxDown && nowMs - touchFxEndMs > 520.0)
        {
            touchFxPart = -1;
        }
        else
        {
            rippleActive = true;
        }
    }

    if (isVisible() && (moved || rippleActive))
        repaint();

    const bool wasPlaying = lastPlaying;
    const bool playingNow = engine.isRhythmPlaying();

    // If an Ending finished and stopped the rhythm, stop the shared metronome too.
    if (wasPlaying && ! playingNow && engine.isMetronomeOn())
        engine.setMetronomeOn (false);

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
    {
        debugPeakMax = 0.0f;
    }
}

} // namespace surface
