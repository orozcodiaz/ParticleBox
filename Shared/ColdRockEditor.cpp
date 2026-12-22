#include "ColdRockEditor.h"

using namespace juce;
using namespace crsui;

ColdRockEditor::ColdRockEditor (ColdRockProcessor& p, const String& sub, const String& description)
    : AudioProcessorEditor (&p), proc (p), subtitle (sub)
{
    setLookAndFeel (&lnf);
    randomScrewAngles (screwAngles, 4);

    sliderAtts.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "output", outFader.slider));
    outFader.slider.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (outFader);

    powerBtn.getProperties().set ("power", true);
    powerBtn.setTooltip (proc.product + " on / off (bypass)");
    addAndMakeVisible (powerBtn);
    attachButton (powerBtn, "bypass");

    rebuildPresetMenu();
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.beforePopup = [this] { rebuildPresetMenu(); };
    presetBox.onChange = [this] { presetMenuChosen (presetBox.getSelectedId()); };
    presetBox.setTooltip ("Factory presets, your presets (User) and Save As / Rename / Delete");
    addAndMakeVisible (presetBox);

    undoBtn.setTooltip ("Undo the last change made on the faceplate (knobs, presets, imports, A/B)");
    redoBtn.setTooltip ("Redo");
    undoBtn.onClick = [this] { proc.extras.doUndo(); refresh(); };
    redoBtn.onClick = [this] { proc.extras.doRedo(); refresh(); };
    aBtn.setTooltip ("A/B compare: slot A");
    bBtn.setTooltip ("A/B compare: slot B (starts as a copy of A)");
    for (auto* b : { &aBtn, &bBtn }) b->getProperties().set ("noLed", true);
    aBtn.onClick = [this] { proc.extras.selectSlot (0); refresh(); };
    bBtn.onClick = [this] { proc.extras.selectSlot (1); refresh(); };
    copyBtn.onClick = [this] { proc.extras.copyToOtherSlot(); showStatus (proc.extras.activeSlot() == 0 ? "COPIED A TO B" : "COPIED B TO A", false); };
    sizeBtn.setTooltip ("Window size (also on right-click)");
    sizeBtn.onClick = [this] { showSizeMenu (&sizeBtn); };
    softBtn.getProperties().set ("ledKey", true);
    softBtn.setTooltip ("Gentle output soft clip: peaks above -3 dBFS are rounded off before the safety limiter. Off = unchanged sound");
    softBtn.onClick = [this]
    {
        proc.extras.softClip.store (! proc.extras.softClip.load());
        refresh();
    };
    for (auto* b : { &undoBtn, &redoBtn, &aBtn, &bBtn, &copyBtn, &sizeBtn, &softBtn }) addAndMakeVisible (*b);

    outFader.setShowInput (proc.getBusCount (true) > 0);   // instruments have no input to meter
    outFader.clip.onClick = [this] { clipUntil = 0; proc.extras.clipped.store (false); outFader.clip.setLit (false); };

    exportBtn.setTooltip ("Save all " + proc.product + " settings to a .json file");
    importBtn.setTooltip ("Load " + proc.product + " settings from a .json file");
    exportBtn.onClick = [this] { exportSettings(); };
    importBtn.onClick = [this] { importSettings(); };
    addAndMakeVisible (exportBtn);
    addAndMakeVisible (importBtn);

    aboutBtn.setTooltip ("About " + proc.product);
    aboutBtn.onClick = [this] { showAbout (true); };
    addAndMakeVisible (aboutBtn);
    about.onClose = [this] { showAbout (false); };
    about.product = proc.product;
    about.model = subtitle;   // model number (CR-xxx)
    about.version = proc.version;
    about.buildDate = __DATE__;
    about.description = description;
    // the formats this build ships (CRS_HAS_CLAP is set by Shared/ColdRockBuild.cmake when the CLAP is built)
    const String dot = "  " + String::charToString ((juce_wchar) 0x00b7) + "  ";
   #if JUCE_MAC
    String formats = "Audio Unit" + dot + "VST3";
   #else
    String formats = "VST3";
   #endif
   #if CRS_HAS_CLAP
    formats << dot << "CLAP";
   #endif
   #if JUCE_MAC
    about.formats = formats + "   |   macOS Universal (Apple Silicon + Intel)";
   #elif JUCE_WINDOWS
    about.formats = formats + "   |   Windows x64";
   #else
    about.formats = formats;
   #endif
}

ColdRockEditor::~ColdRockEditor()
{
    releaseAttachments();
    setLookAndFeel (nullptr);
}

void ColdRockEditor::releaseAttachments()
{
    stopTimer();
    proc.midiLearn.cancelLearn();   // an open learn must not outlive the editor
    sliderAtts.clear();
    buttonAtts.clear();
    knobs.clear();
    knobIDs.clear();
}

void ColdRockEditor::finishSetup()
{
    addChildComponent (about);   // added last so it sits above everything
    if (proc.midiLearn.enabled)
        for (int i = 0; i < (int) knobs.size(); ++i)
        {
            knobs[(size_t) i]->slider.onPopup = [this, i] { showMidiMenu (i); };
            knobs[(size_t) i]->slider.setTooltip (knobs[(size_t) i]->slider.getTooltip() + " Right-click: MIDI Learn.");
        }
    setSize (kW, kH);
    setUiScale (proc.extras.uiScale.load());
    refresh();
    startTimerHz (30);
}

void ColdRockEditor::attach (Knob& k, const char* id)
{
    addAndMakeVisible (k);
    knobs.push_back (&k);
    knobIDs.push_back (id);
    sliderAtts.push_back (std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider));
    if (auto* prm = proc.apvts.getParameter (id))
        k.slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));   // + Alt-click
    k.valueLabel.sync();
}

void ColdRockEditor::attachButton (ToggleButton& b, const char* id)
{
    addAndMakeVisible (b);
    buttonAtts.push_back (std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, b));
}

void ColdRockEditor::refresh()
{
    for (auto* k : knobs) k->valueLabel.sync();
    if (proc.midiLearn.enabled)
    {
        const auto learning = proc.midiLearn.learningID();
        const bool blink = ((Time::getMillisecondCounter() / 380u) & 1u) != 0;
        for (size_t i = 0; i < knobs.size(); ++i)
            knobs[i]->setMidiBadge (proc.midiLearn.ccFor (knobIDs[i]), learning.isNotEmpty() && learning == knobIDs[i], blink);
        if (lastLearnID.isNotEmpty() && learning.isEmpty())   // the CC arrived: tell the user what was bound
        {
            const int cc = proc.midiLearn.ccFor (lastLearnID), idx = knobIDs.size() ? (int) (std::find (knobIDs.begin(), knobIDs.end(), lastLearnID) - knobIDs.begin()) : -1;
            if (cc >= 0 && idx >= 0 && idx < (int) knobs.size()) showStatus ("MIDI  CC " + String (cc) + "  >  " + knobs[(size_t) idx]->getLabel(), false);
        }
        lastLearnID = learning;
    }
    outFader.valueLabel.sync();
    outFader.setLevel (proc.meterOut.load());
    outFader.setInputLevel (proc.meterIn.load());
    const auto now = Time::getMillisecondCounter();
    if (proc.extras.clipped.exchange (false)) clipUntil = now + 2500u;   // hold the lamp for 2.5 s after the last over
    outFader.clip.setLit (clipUntil != 0 && now < clipUntil);
    undoBtn.setEnabled (proc.extras.canUndo());
    redoBtn.setEnabled (proc.extras.canRedo());
    aBtn.setToggleState (proc.extras.activeSlot() == 0, dontSendNotification);
    bBtn.setToggleState (proc.extras.activeSlot() == 1, dontSendNotification);
    copyBtn.setButtonText (proc.extras.activeSlot() == 0 ? "A > B" : "B > A");
    copyBtn.setTooltip (proc.extras.activeSlot() == 0 ? "Copy A to B" : "Copy B to A");
    softBtn.setToggleState (proc.extras.softClip.load(), dontSendNotification);
    if (std::abs (proc.extras.uiScale.load() - uiScale) > 0.01f) setUiScale (proc.extras.uiScale.load());   // session recall
    const bool byp = powerBtn.getToggleState();
    if (byp != lastBypassed) { lastBypassed = byp; repaint(); }
    const auto customName = proc.getPresetName();
    if (customName.isNotEmpty())
    {
        const int sel = presetBox.getSelectedId();
        if ((sel != 0 && sel < kUserBase) || presetBox.getText() != customName) presetBox.setText (customName, dontSendNotification);
    }
    else if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    if (statusText.isNotEmpty() && Time::getMillisecondCounter() > statusUntil) { statusText.clear(); repaint (statusArea()); }
    refreshPlugin();
}

File ColdRockEditor::lastFolder;

void ColdRockEditor::showStatus (const String& text, bool error)
{
    statusText = text; statusError = error;
    statusUntil = Time::getMillisecondCounter() + (error ? 7000u : 4000u);
    repaint (statusArea());
}

void ColdRockEditor::exportSettings()
{
    const auto folder = lastFolder.isDirectory() ? lastFolder : File::getSpecialLocation (File::userDocumentsDirectory);
    auto name = proc.getPresetName();
    if (name.isEmpty()) name = proc.getProgramName (proc.getCurrentProgram());
    const auto fileName = File::createLegalFileName (proc.product + " - " + name + ".json");
    chooser = std::make_unique<FileChooser> ("Export " + proc.product + " settings", folder.getChildFile (fileName), "*.json");
    SafePointer<ColdRockEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
        [safe] (const FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (f == File()) return;   // cancelled
            if (! f.hasFileExtension ("json")) f = f.withFileExtension ("json");
            lastFolder = f.getParentDirectory();
            const bool ok = f.replaceWithText (safe->proc.exportJson());
            safe->showStatus (ok ? "EXPORTED  " + f.getFileName() : "COULD NOT WRITE " + f.getFileName(), ! ok);
        });
}

void ColdRockEditor::importSettings()
{
    const auto folder = lastFolder.isDirectory() ? lastFolder : File::getSpecialLocation (File::userDocumentsDirectory);
    chooser = std::make_unique<FileChooser> ("Import " + proc.product + " settings", folder, "*.json");
    SafePointer<ColdRockEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
        [safe] (const FileChooser& fc)
        {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            if (f == File()) return;
            lastFolder = f.getParentDirectory();
            if (! f.existsAsFile() || f.getSize() > 1024 * 1024) { safe->showStatus ("NOT A SETTINGS FILE", true); return; }
            String report;
            const bool ok = safe->proc.importJson (f.loadFileAsString(), report);
            if (ok) safe->proc.updateHostDisplay();
            safe->showStatus ((ok ? "IMPORTED  " : "IMPORT FAILED: ") + report.toUpperCase(), ! ok);
            safe->refresh();
        });
}

void ColdRockEditor::showAbout (bool show)
{
    for (auto* k : knobs) k->valueLabel.hideEditor (true);
    outFader.valueLabel.hideEditor (true);
    about.setBounds (getLocalBounds());
    about.setVisible (show);
    if (show) { about.toFront (false); about.grabKeyboardFocus(); }
}

void ColdRockEditor::openValueEditorForDemo (int knobIndex, const String& typed)
{
    if (! isPositiveAndBelow (knobIndex, (int) knobs.size())) return;
    auto& lbl = knobs[(size_t) knobIndex]->valueLabel;
    lbl.showEditor();
    if (auto* ed = lbl.getCurrentTextEditor()) { ed->setText (typed, false); ed->selectAll(); }
}

void ColdRockEditor::buildBackground()
{
    const float scale = jmax (2.0f, 2.0f * uiScale);   // crisp on Retina at every window size
    background = Image (Image::ARGB, roundToInt (kW * scale), roundToInt (kH * scale), true);
    Graphics g (background);
    g.addTransform (AffineTransform::scale (scale));
    drawBackground (g);
}

void ColdRockEditor::drawBackground (Graphics& g)
{
    drawFaceplate (g, kW, kH);
    for (auto& [r, title] : panels) drawPanel (g, r.toFloat(), title);
    drawBrand (g, kW, kH, kWood, proc.product, subtitle, proc.version);
    drawWoodCheeks (g, kW, kH, kWood, screwAngles);
}

void ColdRockEditor::paint (Graphics& g)
{
    if (background.isValid()) g.drawImage (background, getLocalBounds().toFloat());
    paintPlugin (g);
    if (statusText.isNotEmpty())
    {
        g.setColour (statusError ? col::red : col::amber);
        g.setFont (font (10.0f, true).withExtraKerningFactor (0.12f));
        g.drawText (statusText, statusArea(), Justification::centredLeft, true);
    }
}

void ColdRockEditor::dimPanelBody (Graphics& g, Rectangle<int> panel)
{
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (panel.withTrimmedTop (44));
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (panel.toFloat(), 10.0f);
}

void ColdRockEditor::paintOverChildren (Graphics& g)
{
    if (lastBypassed)
    {
        for (auto& pr : panels)
        {
            g.setColour (Colours::black.withAlpha (0.42f));
            g.fillRoundedRectangle (pr.first.toFloat(), 10.0f);
        }
        return;
    }
    paintPluginOver (g);
}

void ColdRockEditor::drawLcd (Graphics& g, Rectangle<int> area, const String& caption, const String& value)
{
    engraved (g, caption, area.withHeight (18).toFloat(), font (10.5f, true), 0.25f, Justification::centred, col::dim);
    auto lcd = area.withTrimmedTop (20).withSizeKeepingCentre (110, 26).toFloat();
    g.setColour (Colour (0xff0e0f10)); g.fillRoundedRectangle (lcd, 4.0f);
    g.setColour (Colours::black); g.drawRoundedRectangle (lcd, 4.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (lcd.translated (0.0f, 1.0f), 4.0f, 1.0f);
    g.setColour (col::amber); g.setFont (font (15.0f, true));
    g.drawText (value, lcd, Justification::centred);
}

void ColdRockEditor::resized()
{
    panels.clear();
    const Rectangle<int> outPanel { kW - kWood - 12 - 86, kTop, 86, kPanelH - 32 };   // ABOUT key sits under it
    outFader.setBounds (outPanel.getX() + 6, outPanel.getY() + 50, 74, outPanel.getHeight() - 60);
    presetBox.setBounds (kWood + 18, 42, 250, 34);
    powerBtn.setBounds (presetBox.getRight() + 22, 22, 100, 64);
    exportBtn.setBounds (powerBtn.getRight() + 16, 26, 82, 26);
    importBtn.setBounds (powerBtn.getRight() + 16, 58, 82, 26);
    const int x0 = importBtn.getRight() + 16;   // UNDO / REDO, A B / copy, SIZE / SOFT CLIP: two rows like EXPORT / IMPORT
    undoBtn.setBounds (x0, 26, 56, 26);
    redoBtn.setBounds (x0, 58, 56, 26);
    aBtn.setBounds (x0 + 64, 26, 27, 26);
    bBtn.setBounds (x0 + 93, 26, 27, 26);
    copyBtn.setBounds (x0 + 64, 58, 56, 26);
    sizeBtn.setBounds (x0 + 128, 26, 94, 26);
    softBtn.setBounds (x0 + 128, 58, 94, 26);
    aboutBtn.setBounds (outPanel.getX(), outPanel.getBottom() + 8, outPanel.getWidth(), 24);
    layoutPlugin();
    addPanel (outPanel, "OUT");
    about.setBounds (getLocalBounds());
    buildBackground();
}

void ColdRockEditor::setUiScale (float s)
{
    s = crs::Extras::snapScale (s);
    proc.extras.uiScale.store (s);
    sizeBtn.setButtonText ("SIZE " + String (roundToInt (s * 100.0f)) + "%");
    if (std::abs (s - uiScale) < 0.01f && background.isValid()) return;
    uiScale = s;
    setScaleFactor (s);   // the whole faceplate scales, aspect kept; the host window follows
    buildBackground();
    repaint();
}

void ColdRockEditor::showSizeMenu (Component* target)
{
    PopupMenu m;
    m.setLookAndFeel (&lnf);
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f })
        m.addItem (String (roundToInt (s * 100.0f)) + "%", true, std::abs (s - uiScale) < 0.01f,
                   [safe = SafePointer<ColdRockEditor> (this), s] { if (safe != nullptr) safe->setUiScale (s); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (target));
}

void ColdRockEditor::mouseDown (const MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    PopupMenu m, sizes;
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f })
        sizes.addItem (String (roundToInt (s * 100.0f)) + "%", true, std::abs (s - uiScale) < 0.01f,
                       [safe = SafePointer<ColdRockEditor> (this), s] { if (safe != nullptr) safe->setUiScale (s); });
    m.addSubMenu ("Window size", sizes);
    m.addSeparator();
    m.addItem ("Undo", proc.extras.canUndo(), false, [safe = SafePointer<ColdRockEditor> (this)] { if (safe != nullptr) { safe->proc.extras.doUndo(); safe->refresh(); } });
    m.addItem ("Redo", proc.extras.canRedo(), false, [safe = SafePointer<ColdRockEditor> (this)] { if (safe != nullptr) { safe->proc.extras.doRedo(); safe->refresh(); } });
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (PopupMenu::Options().withMousePosition());
}

//==============================================================================
// Preset menu: factory presets, then "User" presets from ~/Library/Audio/Presets/Cold Rock Software/<Plugin>/
void ColdRockEditor::rebuildPresetMenu()
{
    const int keepId = presetBox.getSelectedId();
    const auto keepText = presetBox.getText();
    presetBox.clear (dontSendNotification);
    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    userFiles = crs::Extras::userPresets (proc.product);
    presetBox.addSectionHeading ("User");
    for (int i = 0; i < userFiles.size(); ++i) presetBox.addItem (userFiles[i].getFileNameWithoutExtension(), kUserBase + i);
    if (userFiles.isEmpty()) { presetBox.addItem ("(none yet: Save As...)", kUserBase - 1); presetBox.setItemEnabled (kUserBase - 1, false); }
    presetBox.addSeparator();
    const bool onUser = currentUserPreset() != File();
    presetBox.addItem ("Save As...", kCmdSave);
    presetBox.addItem ("Rename...", kCmdRename);
    presetBox.addItem ("Delete", kCmdDelete);
    presetBox.addItem ("Show Presets Folder", kCmdFolder);
    presetBox.setItemEnabled (kCmdRename, onUser);
    presetBox.setItemEnabled (kCmdDelete, onUser);
    // keep showing what was shown (a user preset gets its tick in the list)
    const auto f = currentUserPreset();
    if (f != File()) presetBox.setSelectedId (kUserBase + userFiles.indexOf (f), dontSendNotification);
    else if (keepId > 0 && keepId < kUserBase) presetBox.setSelectedId (keepId, dontSendNotification);
    else presetBox.setText (keepText, dontSendNotification);
}

File ColdRockEditor::currentUserPreset() const
{
    const auto name = proc.getPresetName();
    if (name.isEmpty()) return {};
    for (auto& f : userFiles) if (f.getFileNameWithoutExtension() == name) return f;
    return {};
}

void ColdRockEditor::presetMenuChosen (int id)
{
    if (id <= 0) return;
    if (id < kUserBase)   // factory preset
    {
        const int idx = id - 1;
        if (idx != proc.getCurrentProgram() || proc.getPresetName().isNotEmpty())
        {
            proc.setCurrentProgram (idx);
            proc.updateHostDisplay();
        }
        return;
    }
    if (id < kCmdSave)   // user preset
    {
        if (isPositiveAndBelow (id - kUserBase, userFiles.size())) loadUserPreset (userFiles[id - kUserBase]);
        refresh();
        return;
    }
    const auto userFile = currentUserPreset();
    presetBox.setText ({}, dontSendNotification);
    refresh();   // put the current name back in the box; commands are not selections
    SafePointer<ColdRockEditor> safe (this);
    if (id == kCmdSave)
    {
        auto initial = proc.getPresetName();
        if (initial.isEmpty()) initial = proc.getProgramName (proc.getCurrentProgram());
        askName ("Save preset as", initial, [safe] (String name)
        {
            if (safe == nullptr) return;
            const auto target = crs::Extras::userPresetFolder (safe->proc.product).getChildFile (File::createLegalFileName (name) + ".json");
            if (! target.existsAsFile()) { safe->saveUserPreset (name, false); return; }
            AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Replace preset?").withMessage ("A user preset called \"" + name + "\" already exists.")
                                      .withButton ("Replace", 1).withButton ("Cancel", 0).withAssociatedComponent (safe.getComponent()),
                                    [safe, name] (int r) { if (safe != nullptr && r == 1) safe->saveUserPreset (name, true); });
        });
    }
    else if (id == kCmdRename && userFile != File())
    {
        askName ("Rename preset", userFile.getFileNameWithoutExtension(), [safe, userFile] (String name)
        {
            if (safe == nullptr) return;
            const auto target = userFile.getSiblingFile (File::createLegalFileName (name) + ".json");
            if (target.exists() && target != userFile) { safe->showStatus ("A PRESET CALLED " + name.toUpperCase() + " ALREADY EXISTS", true); return; }
            // the file keeps its settings; only its name (file name and the name inside) changes
            auto json = JSON::parse (userFile.loadFileAsString());
            if (auto* o = json.getDynamicObject()) o->setProperty ("name", name);
            const bool ok = userFile.moveFileTo (target) && (json.isObject() ? target.replaceWithText (JSON::toString (json, false, 4)) : true);
            if (ok) safe->proc.setPresetName (name);
            safe->showStatus (ok ? "RENAMED TO  " + name.toUpperCase() : String ("COULD NOT RENAME THE PRESET"), ! ok);
            safe->refresh();
        });
    }
    else if (id == kCmdDelete && userFile != File())
    {
        AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::WarningIcon)
                                  .withTitle ("Delete preset?").withMessage ("\"" + userFile.getFileNameWithoutExtension() + "\" will be moved to the " + String ((SystemStats::getOperatingSystemType() & SystemStats::Windows) != 0 ? "Recycle Bin" : "Trash") + ". The current sound stays.")
                                  .withButton ("Delete", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
                                [safe, userFile] (int r)
                                {
                                    if (safe == nullptr || r != 1) return;
                                    const bool ok = userFile.moveToTrash();
                                    safe->showStatus (ok ? "MOVED TO TRASH  " + userFile.getFileNameWithoutExtension().toUpperCase() : String ("COULD NOT DELETE THE PRESET"), ! ok);
                                });
    }
    else if (id == kCmdFolder)
    {
        const auto folder = crs::Extras::userPresetFolder (proc.product);
        folder.createDirectory();
        folder.startAsProcess();
    }
}

void ColdRockEditor::askName (const String& title, const String& initial, std::function<void (String)> done)
{
    nameDialog = std::make_unique<AlertWindow> (title, "Name:", MessageBoxIconType::NoIcon, this);
    nameDialog->setLookAndFeel (&lnf);
    nameDialog->addTextEditor ("name", initial);
    nameDialog->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    nameDialog->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    if (auto* ed = nameDialog->getTextEditor ("name")) ed->selectAll();
    SafePointer<ColdRockEditor> safe (this);
    nameDialog->enterModalState (true, ModalCallbackFunction::create ([safe, done] (int r)
    {
        if (safe == nullptr || safe->nameDialog == nullptr) return;
        const auto name = safe->nameDialog->getTextEditorContents ("name").trim().substring (0, 60);
        if (r == 1 && File::createLegalFileName (name).isNotEmpty()) done (name);
    }), false);
}

bool ColdRockEditor::saveUserPreset (const String& name, bool overwrite)
{
    const auto folder = crs::Extras::userPresetFolder (proc.product);
    const auto f = folder.getChildFile (File::createLegalFileName (name) + ".json");
    if (f.existsAsFile() && ! overwrite) return false;
    const auto oldName = proc.getPresetName();
    proc.setPresetName (f.getFileNameWithoutExtension());   // the file and the menu carry the same name
    const bool ok = folder.createDirectory().wasOk() && f.replaceWithText (proc.exportJson());
    if (! ok) proc.setPresetName (oldName);
    else proc.updateHostDisplay();
    showStatus (ok ? "SAVED  " + f.getFileNameWithoutExtension().toUpperCase() : String ("COULD NOT WRITE ") + f.getFullPathName().toUpperCase(), ! ok);
    rebuildPresetMenu();
    refresh();
    return ok;
}

bool ColdRockEditor::loadUserPreset (const File& f)
{
    if (! f.existsAsFile() || f.getSize() > 1024 * 1024) { showStatus ("NOT A SETTINGS FILE", true); return false; }
    String report;
    const bool ok = proc.importJson (f.loadFileAsString(), report);
    if (ok) { proc.setPresetName (f.getFileNameWithoutExtension()); proc.updateHostDisplay(); }
    showStatus (ok ? "LOADED  " + f.getFileNameWithoutExtension().toUpperCase() : "COULD NOT LOAD: " + report.toUpperCase(), ! ok);
    return ok;
}

//==============================================================================
namespace crsui
{
void drawScreen (Graphics& g, Rectangle<float> b)
{
    g.setColour (Colours::black); g.fillRoundedRectangle (b.expanded (1.0f), 7.0f);
    g.setGradientFill (ColourGradient (Colour (0xff0a0b0c), 0, b.getY(), Colour (0xff15171a), 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (Colours::white.withAlpha (0.09f)); g.drawRoundedRectangle (b.expanded (1.0f).translated (0.0f, 1.0f), 7.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.045f));
    for (int i = 1; i < 8; ++i) g.drawVerticalLine (roundToInt (b.getX() + b.getWidth() * (float) i / 8.0f), b.getY(), b.getBottom());
}

void drawTag (Graphics& g, Point<float> p, const String& text)
{
    drawLed (g, { p.x + 3.0f, p.y + 6.0f }, 3.0f, true);
    g.setColour (col::amber); g.setFont (font (10.0f, true).withExtraKerningFactor (0.15f));
    g.drawText (text, Rectangle<float> (p.x + 9.0f, p.y, 60.0f, 12.0f), Justification::centredLeft);
}

void drawWetRoll (Graphics& g, Rectangle<float> upper, ColdRockProcessor& proc, const String& caption)
{
    g.setColour (Colours::white.withAlpha (0.045f));
    g.drawHorizontalLine (roundToInt (upper.getCentreY()), upper.getX(), upper.getRight());
    auto m = [] (float v) { return std::pow (jlimit (0.0f, 1.0f, v), 0.6f); };
    const int N = ColdRockProcessor::histSize;
    const int pos = proc.histPos.load (std::memory_order_acquire);
    const float yc = upper.getCentreY(), hh = upper.getHeight() * 0.5f - 2.0f;
    Path env; env.startNewSubPath (upper.getX(), yc);
    for (int i = 0; i < N; ++i)
        env.lineTo (upper.getX() + upper.getWidth() * (float) i / (float) (N - 1), yc - m (proc.histL[(pos + i) % N].load (std::memory_order_relaxed)) * hh);
    for (int i = N - 1; i >= 0; --i)
        env.lineTo (upper.getX() + upper.getWidth() * (float) i / (float) (N - 1), yc + m (proc.histR[(pos + i) % N].load (std::memory_order_relaxed)) * hh);
    env.closeSubPath();
    g.setGradientFill (ColourGradient (col::amber.withAlpha (0.55f), 0, yc, col::amber.withAlpha (0.10f), 0, upper.getY(), false));
    g.fillPath (env);
    g.setColour (col::amber.withAlpha (0.25f)); g.strokePath (env, PathStrokeType (3.0f));
    g.setColour (col::amberHot.withAlpha (0.9f)); g.strokePath (env, PathStrokeType (1.0f));
    g.setFont (font (10.0f, true).withExtraKerningFactor (0.15f));
    const float tw = (float) caption.length() * 7.0f + 8.0f;
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (upper.getX() - 3.0f, upper.getY() - 1.0f, tw, 14.0f, 3.0f);
    g.setColour (col::dim);
    g.drawText (caption, upper.withHeight (12.0f), Justification::topLeft);
}
} // namespace crsui

void ColdRockEditor::showMidiMenu (int index)
{
    if (! proc.midiLearn.enabled || index < 0 || index >= (int) knobs.size()) return;
    const String id = knobIDs[(size_t) index], label = knobs[(size_t) index]->getLabel();
    const int cc = proc.midiLearn.ccFor (id);
    const bool learning = proc.midiLearn.learningID() == id;
    SafePointer<ColdRockEditor> safe (this);
    PopupMenu m;
    m.addSectionHeader ("MIDI  " + label + (cc >= 0 ? "  (CC " + String (cc) + ")" : String()));
    m.addItem ("MIDI Learn", true, learning, [safe, id, label, learning]
    {
        if (safe == nullptr) return;
        if (learning) { safe->proc.midiLearn.cancelLearn(); safe->lastLearnID = {}; safe->showStatus ("MIDI learn cancelled", false); return; }
        safe->proc.midiLearn.startLearn (id);
        safe->lastLearnID = id;
        safe->showStatus ("MIDI LEARN  move a controller (CC) to bind it to " + label, false);
    });
    m.addItem ("Forget MIDI", cc >= 0, false, [safe, id]
    {
        if (safe == nullptr) return;
        safe->proc.midiLearn.forget (id);
        safe->showStatus ("MIDI mapping removed", false);
    });
    m.addSeparator();
    m.addItem ("Clear all MIDI", proc.midiLearn.numMapped() > 0 || proc.midiLearn.learningID().isNotEmpty(), false, [safe]
    {
        if (safe == nullptr) return;
        safe->proc.midiLearn.clearAll();
        safe->lastLearnID = {};
        safe->showStatus ("All MIDI mappings cleared", false);
    });
    m.setLookAndFeel (&lnf);
    m.showMenuAsync (PopupMenu::Options().withMousePosition());
}
