#pragma once
// Common editor base (identical in every plugin's Shared/ folder): graphite faceplate, walnut cheeks with randomly
// rotated screws, brand header, preset menu with factory + user presets, POWER key (host bypass), EXPORT / IMPORT of
// settings files (JSON), UNDO / REDO, A/B compare, window SIZE, SOFT CLIP, ABOUT overlay, OUT panel with output fader,
// input meter (effects) and CLIP lamp, value-label sync.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ColdRockUI.h"
#include "ColdRockProcessor.h"

class ColdRockEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    // preset menu: factory presets keep their ids (index + 1); user presets and the menu commands live above these
    static constexpr int kUserBase = 10000, kCmdSave = 20001, kCmdRename = 20002, kCmdDelete = 20003, kCmdFolder = 20004;

    ColdRockEditor (ColdRockProcessor&, const juce::String& subtitle, const juce::String& description);
    ~ColdRockEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void refresh();                     // timer: pull processor state into the UI
    void showAbout (bool show);
    void openValueEditorForDemo (int knobIndex, const juce::String& typed);   // snapshot tool
    void exportSettings();              // EXPORT key: native save dialog -> .json
    void importSettings();              // IMPORT key: native open dialog -> validate + apply
    void showStatus (const juce::String& text, bool error);   // short message under the preset menu
    void setUiScale (float scale);      // 0.75 / 1 / 1.25 / 1.5, kept in the plugin state
    void rebuildPresetMenu();           // factory list, then the User section from the presets folder, then commands
    bool saveUserPreset (const juce::String& name, bool overwrite);   // writes <presets folder>/<name>.json
    bool loadUserPreset (const juce::File&);
    void mouseDown (const juce::MouseEvent&) override;   // right-click on the faceplate: window size + undo / redo
    void showMidiMenu (int knobIndex);   // right-click on a knob (instruments): MIDI Learn / Forget MIDI / Clear all MIDI
    int numKnobs() const { return (int) knobs.size(); }

protected:
    virtual void layoutPlugin() = 0;    // set child bounds + addPanel() calls
    virtual void refreshPlugin() {}
    virtual void paintPlugin (juce::Graphics&) {}
    virtual void paintPluginOver (juce::Graphics&) {}
    virtual void drawBackground (juce::Graphics&);   // static backdrop, cached at 2x; default = graphite faceplate

    void finishSetup();                 // call at the end of the derived constructor
    void releaseAttachments();          // call first in the derived destructor (attachments outlive no widget)
    void attach (crsui::Knob&, const char* paramID);
    void attachButton (juce::ToggleButton&, const char* paramID);
    void addPanel (juce::Rectangle<int> r, const juce::String& title) { panels.push_back ({ r, title }); }
    static void drawLcd (juce::Graphics&, juce::Rectangle<int> area, const juce::String& caption, const juce::String& value);
    static void dimPanelBody (juce::Graphics&, juce::Rectangle<int> panel);

    // standard geometry
    static constexpr int kW = crsui::kEditorW, kH = crsui::kEditorH, kWood = crsui::kWoodW;
    static constexpr int kTop = 104, kPanelH = kH - kTop - 16;
    static juce::Rectangle<int> statusArea() { return { kWood + 20, 87, 640, 15 }; }
    static juce::Rectangle<int> gridCell (juce::Rectangle<int> panel, int col, int row, int cols = 3)
    {
        const int cw = (panel.getWidth() - 14) / cols;
        return { panel.getX() + 7 + col * cw, panel.getY() + 50 + row * 156, cw, 154 };
    }

    ColdRockProcessor& proc;
    crsui::LNF lnf;
    std::vector<crsui::Knob*> knobs;
    std::vector<juce::String> knobIDs;   // parameter ID of each knob (same order)
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> panels;
    bool lastBypassed = false;

    juce::String subtitle;
    crsui::Fader outFader;
    juce::ToggleButton powerBtn { "POWER" };
    struct PresetBox : public juce::ComboBox
    {
        std::function<void()> beforePopup;
        void showPopup() override { if (beforePopup) beforePopup(); juce::ComboBox::showPopup(); }
    } presetBox;
    juce::TextButton aboutBtn { "ABOUT" };
    juce::TextButton exportBtn { "EXPORT" }, importBtn { "IMPORT" };
    juce::TextButton undoBtn { "UNDO" }, redoBtn { "REDO" }, aBtn { "A" }, bBtn { "B" }, copyBtn { "A > B" };
    juce::TextButton sizeBtn { "SIZE 100%" }, softBtn { "SOFT CLIP" };
    juce::String statusText; bool statusError = false; juce::uint32 statusUntil = 0;
    float screwAngles[4] {};

private:
    void timerCallback() override { refresh(); }
    void buildBackground();
    void showSizeMenu (juce::Component* target);
    void presetMenuChosen (int id);
    void askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
    juce::File currentUserPreset() const;   // the user preset file whose name the menu shows, if any
    juce::Array<juce::File> userFiles;
    juce::uint32 clipUntil = 0;
    juce::String lastLearnID;   // MIDI learn: the knob we told the user about (status line when the CC arrives)
    float uiScale = 1.0f;
    std::unique_ptr<juce::AlertWindow> nameDialog;

    crsui::AboutOverlay about;
    juce::TooltipWindow tooltipWindow { this, 700 };   // without one, setTooltip() texts never show
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;
    juce::Image background;
    std::unique_ptr<juce::FileChooser> chooser;
    static juce::File lastFolder;
};

namespace crsui
{
    // dark display window + rolling wet L/R envelope from the processor history
    void drawScreen (juce::Graphics&, juce::Rectangle<float> b);
    void drawWetRoll (juce::Graphics&, juce::Rectangle<float> area, ColdRockProcessor&, const juce::String& caption);
    void drawTag (juce::Graphics&, juce::Point<float> topLeft, const juce::String& text);
}
