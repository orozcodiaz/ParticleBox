#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace crsui
{
namespace col
{
    const juce::Colour plateTop  { 0xff303236 }, plateBot { 0xff1c1d20 };
    const juce::Colour engrave   { 0xffc7c9cd }, dim { 0xff8d9096 };
    const juce::Colour amber     { 0xffffa53a }, amberHot { 0xffffd27a }, red { 0xffff5a3c };
    const juce::Colour well      { 0xff141517 }, edgeLight { 0x22ffffff }, edgeDark { 0xaa000000 };
}

juce::Font font (float height, bool bold = true, bool italic = false);

// Shared Cold Rock Software drawing helpers (identical look across the Cold Rock Software plugins; this file is the
// same in every plugin's Shared/ folder)
void engraved (juce::Graphics&, const juce::String& text, juce::Rectangle<float> r, juce::Font f, float kerning,
               juce::Justification j, juce::Colour c = col::engrave);
void drawLed (juce::Graphics&, juce::Point<float> centre, float radius, bool on);
void fillAluminium (juce::Graphics&, juce::Point<float> centre, float radius);
void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float angle);
void drawWalnut (juce::Graphics&, juce::Rectangle<float> r, bool left, int seed, float screwTop, float screwBottom);
void drawFaceplate (juce::Graphics&, int w, int h);
void drawBrand (juce::Graphics&, int w, int h, int wood, const juce::String& product, const juce::String& subtitle,
               const juce::String& version, bool presetLabel = true);
void drawWoodCheeks (juce::Graphics&, int w, int h, int wood, const float* screwAngles4);
void randomScrewAngles (float* out, int n);

// Standard Cold Rock editor geometry
// Effects use the standard faceplate; instruments and Hearth define CRS_LARGE_FACEPLATE=1 in CMakeLists.txt
#if CRS_LARGE_FACEPLATE
constexpr int kEditorW = 1300, kEditorH = 772, kWoodW = 56;
#else
constexpr int kEditorW = 1060, kEditorH = 552, kWoodW = 56;
#endif

class LNF : public juce::LookAndFeel_V4
{
public:
    LNF();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 12; }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (15.0f); }
    juce::Font getPopupMenuFont() override { return font (15.0f, true); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// Slider with fine adjust: hold Cmd or Shift while dragging for 1/10 of the normal speed (switching the key mid-drag
// does not jump). Double-click returns to the default (set by the editor), Alt-click too.
class FineSlider : public juce::Slider
{
public:
    FineSlider();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<void()> onPopup;   // right-click (e.g. the MIDI learn menu); unset = right-click behaves as before
    static bool isFine (juce::ModifierKeys m) noexcept { return m.isCommandDown() || m.isShiftDown(); }
    static constexpr float fineRatio = 0.1f;
private:
    juce::Point<float> lastPos, virtualPos;
    bool popupClick = false;
};

// Amber value readout; click to type a value (Enter applies, Escape cancels)
class ValueLabel : public juce::Label
{
public:
    explicit ValueLabel (juce::Slider&);
    void sync();
    std::function<bool (const juce::String&)> accepts;
protected:
    juce::TextEditor* createEditorComponent() override;
private:
    juce::Slider& slider;
};

class Knob : public juce::Component
{
public:
    explicit Knob (juce::String nameIn, bool bipolar = false);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    // MIDI learn badge in the top-right corner: "CC 74" when mapped, a blinking amber lamp + "LEARN" while learning
    void setMidiBadge (int cc, bool learning, bool blinkOn);
    const juce::String& getLabel() const noexcept { return name; }
    FineSlider slider;
    ValueLabel valueLabel { slider };
private:
    juce::String name;
    int badgeCC = -1; bool badgeLearning = false, badgeBlink = false;
};

// card background of the ABOUT overlay
void drawCard (juce::Graphics&, juce::Rectangle<float> card);

// the small square "X" key used to close an overlay
class CloseKey : public juce::Button
{
public:
    CloseKey() : juce::Button ("Close") { setTooltip ("Close"); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// Text link in the ABOUT card (amber, underlined on hover); opens the URL in the default browser
class LinkKey : public juce::Button
{
public:
    LinkKey (const juce::String& text, const juce::String& url);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void clicked() override;
    const juce::String url;
};

class AboutOverlay : public juce::Component
{
public:
    AboutOverlay();
    juce::String product, version, buildDate, description, formats, model;
    std::function<void()> onClose;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override {}   // clicks on the dimmed area do nothing; use the close key
    juce::Rectangle<float> cardBounds() const { return juce::Rectangle<float> (560.0f, 360.0f).withCentre (getLocalBounds().toFloat().getCentre()); }
    static constexpr const char* website = "coldrocksoftware.com";
    LinkKey siteLink { website, "https://coldrocksoftware.com" };
private:
    CloseKey closeKey;
};

// Small red CLIP lamp on top of the output ladder: lit while the signal hit 0 dBFS before the safety limiter
class ClipLamp : public juce::Component, public juce::SettableTooltipClient
{
public:
    ClipLamp();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void setLit (bool);
    std::function<void()> onClick;
private:
    bool lit = false;
};

// OUT panel: output fader + output LED ladder (+ CLIP lamp); effects also show a slim input ladder on the left
class Fader : public juce::Component
{
public:
    Fader();
    void setLevel (float peak);
    void setInputLevel (float peak);
    void setShowInput (bool);
    void paint (juce::Graphics&) override;
    void resized() override;
    FineSlider slider;
    ValueLabel valueLabel { slider };
    ClipLamp clip;
private:
    float level = 0.0f, inLevel = 0.0f;
    bool showInput = false;
    juce::Rectangle<float> meterArea, inArea;
};

} // namespace crsui
