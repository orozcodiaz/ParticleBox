#include "ColdRockUI.h"

// UI face: Avenir Next on macOS; Windows has no Avenir, so use Segoe UI there
#ifndef CRS_FACE_NAME
 #if JUCE_WINDOWS
  #define CRS_FACE_NAME "Segoe UI"
 #elif JUCE_LINUX
  #define CRS_FACE_NAME juce::Font::getDefaultSansSerifFontName()   // the distribution's sans (fontconfig)
 #else
  #define CRS_FACE_NAME "Avenir Next"
 #endif
#endif

using namespace juce;

namespace crsui
{
Font font (float height, bool bold, bool italic)
{
    int style = Font::plain;
    if (bold) style |= Font::bold;
    if (italic) style |= Font::italic;
    return Font (FontOptions (CRS_FACE_NAME, height, style));
}

// Text that looks cut into the faceplate: shadow above, faint highlight below.
void engraved (Graphics& g, const String& text, Rectangle<float> r, Font f, float kerning,
                      Justification j, Colour c)
{
    g.setFont (f.withExtraKerningFactor (kerning));
    g.setColour (Colours::black.withAlpha (0.75f)); g.drawText (text, r.translated (0.0f, -1.0f), j, false);
    g.setColour (Colours::white.withAlpha (0.10f)); g.drawText (text, r.translated (0.0f, 1.0f), j, false);
    g.setColour (c); g.drawText (text, r, j, false);
}

void drawLed (Graphics& g, Point<float> c, float r, bool on)
{
    if (on)
    {
        ColourGradient glow (col::amber.withAlpha (0.45f), c.x, c.y, col::amber.withAlpha (0.0f), c.x + r * 3.2f, c.y, true);
        g.setGradientFill (glow); g.fillEllipse (c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
        ColourGradient body (col::amberHot, c.x - r * 0.3f, c.y - r * 0.3f, col::amber.darker (0.2f), c.x + r, c.y + r, true);
        g.setGradientFill (body);
    }
    else
        g.setColour (Colour (0xff3a2a1c));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 1.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.6f : 0.12f));
    g.fillEllipse (c.x - r * 0.45f, c.y - r * 0.6f, r * 0.6f, r * 0.45f);
}

void fillAluminium (Graphics& g, Point<float> c, float r)
{
    ColourGradient al (Colour (0xffe1e3e6), c.x - r, c.y - r, Colour (0xff7d8086), c.x + r, c.y + r, false);
    al.addColour (0.45, Colour (0xffb9bcc1));
    al.addColour (0.6, Colour (0xffd2d4d8));
    g.setGradientFill (al);
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    for (float rr = 1.5f; rr < r; rr += 1.3f)   // spun-metal rings
    {
        g.setColour (((int) (rr * 3.7f) & 1) ? Colours::white.withAlpha (0.07f) : Colours::black.withAlpha (0.05f));
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 0.7f);
    }
    ColourGradient hl (Colours::white.withAlpha (0.35f), c.x - r * 0.5f, c.y - r * 0.7f, Colours::white.withAlpha (0.0f), c.x, c.y, true);
    g.setGradientFill (hl); g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
}

//==============================================================================
LNF::LNF()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xff1b1c1e));
    setColour (PopupMenu::textColourId, col::engrave);
    setColour (PopupMenu::highlightedBackgroundColourId, col::amber.withAlpha (0.9f));
    setColour (PopupMenu::highlightedTextColourId, Colours::black);
    setColour (ComboBox::textColourId, col::amber);
    setColour (ComboBox::arrowColourId, col::dim);
    setColour (Label::textColourId, col::amber);
}

void LNF::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                            float startAngle, float endAngle, Slider& s)
{
    auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);

    // LED-style value ring
    const float ringR = radius - 4.0f;
    Path track; track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, startAngle, endAngle, true);
    g.setColour (Colours::black.withAlpha (0.65f));
    g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colours::white.withAlpha (0.05f));
    g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (0.0f, 1.0f));
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    Path val; val.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (col::amber.withAlpha (0.18f));
    g.strokePath (val, PathStrokeType (9.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (col::amber);
    g.strokePath (val, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));

    // scale dots
    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
        const auto p = c.getPointOnCircumference (ringR - 9.0f, a);
        g.setColour (col::dim.withAlpha (0.55f));
        g.fillEllipse (p.x - 1.0f, p.y - 1.0f, 2.0f, 2.0f);
    }

    // machined black skirt with knurling
    const float R = radius * 0.68f;
    Path body; body.addEllipse (c.x - R, c.y - R, R * 2, R * 2);
    DropShadow (Colours::black.withAlpha (0.75f), roundToInt (R * 0.4f), { 0, roundToInt (R * 0.16f) }).drawForPath (g, body);
    g.setGradientFill (ColourGradient (Colour (0xff45474c), c.x, c.y - R, Colour (0xff0d0e0f), c.x, c.y + R, false));
    g.fillPath (body);
    for (int i = 0; i < 60; ++i)
    {
        const float a = angle + (float) i * MathConstants<float>::twoPi / 60.0f;
        const auto p1 = c.getPointOnCircumference (R * 0.86f, a), p2 = c.getPointOnCircumference (R * 0.99f, a);
        g.setColour ((i & 1) ? Colours::black.withAlpha (0.55f) : Colours::white.withAlpha (0.07f));
        g.drawLine ({ p1, p2 }, 1.1f);
    }
    g.setColour (Colours::white.withAlpha (0.14f)); g.drawEllipse (c.x - R, c.y - R, R * 2, R * 2, 1.0f);

    // brushed-aluminium cap
    const float Rc = R * 0.72f;
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (c.x - Rc - 1.5f, c.y - Rc - 0.5f, Rc * 2 + 3.0f, Rc * 2 + 3.0f);
    fillAluminium (g, c, Rc);

    // amber indicator line
    const auto p1 = c.getPointOnCircumference (Rc * 0.30f, angle), p2 = c.getPointOnCircumference (R * 0.95f, angle);
    g.setColour (Colours::black.withAlpha (0.55f)); g.drawLine ({ p1, p2 }, 4.0f);
    g.setColour (col::amber); g.drawLine ({ p1, p2 }, 2.4f);
}

void LNF::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                            Slider::SliderStyle, Slider&)
{
    const float cx = (float) x + (float) w * 0.5f;
    const auto slot = Rectangle<float> (cx - 3.0f, (float) y, 6.0f, (float) h);
    g.setColour (Colours::black.withAlpha (0.85f)); g.fillRoundedRectangle (slot, 3.0f);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (slot.translated (0.0f, 1.0f), 3.0f, 1.0f);
    g.setColour (col::amber.withAlpha (0.55f));
    g.fillRoundedRectangle (slot.withTop (pos).reduced (2.0f, 0.0f), 1.0f);

    for (int i = 0; i <= 12; ++i)
    {
        const float yy = (float) y + (float) h * (float) i / 12.0f;
        g.setColour (col::dim.withAlpha (i % 3 == 0 ? 0.6f : 0.3f));
        g.drawHorizontalLine (roundToInt (yy), cx - (i % 3 == 0 ? 16.0f : 12.0f), cx - 7.0f);
    }

    auto thumb = Rectangle<float> (38.0f, 22.0f).withCentre ({ cx, pos });
    Path tp; tp.addRoundedRectangle (thumb, 3.0f);
    DropShadow (Colours::black.withAlpha (0.8f), 9, { 0, 4 }).drawForPath (g, tp);
    ColourGradient al (Colour (0xffd8dadd), thumb.getX(), thumb.getY(), Colour (0xff6f7277), thumb.getX(), thumb.getBottom(), false);
    al.addColour (0.5, Colour (0xffa9acb1));
    g.setGradientFill (al); g.fillPath (tp);
    for (float yy = thumb.getY() + 2.0f; yy < thumb.getBottom() - 1.0f; yy += 1.5f)
    {
        g.setColour (Colours::white.withAlpha (0.08f));
        g.drawHorizontalLine (roundToInt (yy), thumb.getX() + 2.0f, thumb.getRight() - 2.0f);
    }
    g.setColour (Colours::black.withAlpha (0.8f)); g.fillRect (thumb.getX() + 4.0f, pos - 1.5f, thumb.getWidth() - 8.0f, 3.0f);
    g.setColour (col::amber); g.fillRect (thumb.getX() + 4.0f, pos - 0.5f, thumb.getWidth() - 8.0f, 1.0f);
}

static void drawPowerKey (Graphics& g, ToggleButton& b, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    const bool on = ! b.getToggleState();          // toggle state == bypassed
    auto key = Rectangle<float> (72.0f, 34.0f).withCentre ({ r.getCentreX(), r.getY() + 19.0f });
    Path kp; kp.addRoundedRectangle (key, 5.0f);
    DropShadow (Colours::black.withAlpha (0.8f), 8, { 0, 3 }).drawForPath (g, kp);
    g.setGradientFill (ColourGradient (Colour (down ? 0xff1d1e20 : (highlighted ? 0xff3c3e42 : 0xff34363a)), key.getX(), key.getY(),
                                       Colour (0xff141517), key.getX(), key.getBottom(), false));
    g.fillPath (kp);
    g.setColour (Colours::black); g.drawRoundedRectangle (key, 5.0f, 1.2f);
    g.setColour (Colours::white.withAlpha (0.13f)); g.drawHorizontalLine (roundToInt (key.getY() + 1.5f), key.getX() + 4.0f, key.getRight() - 4.0f);

    // power symbol
    const auto ic = Point<float> (key.getX() + 24.0f, key.getCentreY());
    const float ir = 8.0f;
    Path sym;
    sym.addCentredArc (ic.x, ic.y, ir, ir, 0.0f, 0.75f, MathConstants<float>::twoPi - 0.75f, true);
    sym.startNewSubPath (ic.x, ic.y - ir - 2.0f); sym.lineTo (ic.x, ic.y - 1.0f);
    if (on)
    {
        g.setColour (col::amber.withAlpha (0.25f));
        g.strokePath (sym, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (on ? col::amberHot : col::dim.withAlpha (0.7f));
    g.strokePath (sym, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    drawLed (g, { key.getRight() - 18.0f, key.getCentreY() }, 4.5f, on);

    engraved (g, on ? "POWER" : "BYPASSED", r.withTop (key.getBottom() + 5.0f).withHeight (16.0f), font (11.5f), 0.22f,
              Justification::centred, on ? col::engrave : col::amber);
}

void LNF::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool down)
{
    if ((bool) b.getProperties().getWithDefault ("power", false)) { drawPowerKey (g, b, highlighted, down); return; }
    if ((bool) b.getProperties().getWithDefault ("compact", false))
    {
        auto key = Rectangle<float> (40.0f, 22.0f).withCentre (b.getLocalBounds().toFloat().getCentre());
        Path kp; kp.addRoundedRectangle (key, 4.0f);
        DropShadow (Colours::black.withAlpha (0.7f), 5, { 0, 2 }).drawForPath (g, kp);
        g.setGradientFill (ColourGradient (Colour (down ? 0xff1d1e20 : (highlighted ? 0xff3a3c40 : 0xff323438)), key.getX(), key.getY(),
                                           Colour (0xff151618), key.getX(), key.getBottom(), false));
        g.fillPath (kp);
        g.setColour (Colours::black); g.drawRoundedRectangle (key, 4.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (roundToInt (key.getY() + 1.5f), key.getX() + 3.0f, key.getRight() - 3.0f);
        drawLed (g, key.getCentre(), 3.6f, b.getToggleState());
        return;
    }
    const auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    auto key = Rectangle<float> (50.0f, 24.0f).withCentre ({ r.getCentreX(), r.getY() + 15.0f });

    Path kp; kp.addRoundedRectangle (key, 4.0f);
    DropShadow (Colours::black.withAlpha (0.7f), 6, { 0, 2 }).drawForPath (g, kp);
    g.setGradientFill (ColourGradient (Colour (down ? 0xff1d1e20 : (highlighted ? 0xff3a3c40 : 0xff323438)), key.getX(), key.getY(),
                                       Colour (0xff151618), key.getX(), key.getBottom(), false));
    g.fillPath (kp);
    g.setColour (Colours::black); g.drawRoundedRectangle (key, 4.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (roundToInt (key.getY() + 1.5f), key.getX() + 3.0f, key.getRight() - 3.0f);
    drawLed (g, key.getCentre(), 4.0f, on);

    engraved (g, b.getButtonText(), r.withTop (key.getBottom() + 5.0f).withHeight (18.0f), font (12.5f), 0.18f, Justification::centred);
}

void LNF::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    const auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Colour (0xff0e0f10)); g.fillRoundedRectangle (r, 5.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), 0, 0, Colours::transparentBlack, 0, 8, false));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colours::black); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (r.translated (0.0f, 1.0f), 5.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 5.0f, ay - 2.5f); arrow.lineTo (ax, ay + 2.5f); arrow.lineTo (ax + 5.0f, ay - 2.5f);
    g.setColour (col::dim); g.strokePath (arrow, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

void LNF::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

//==============================================================================
FineSlider::FineSlider()
{
    // Cmd / Ctrl / Alt would otherwise switch JUCE sliders into velocity mode; here Cmd and Shift mean fine adjust
    setVelocityModeParameters (1.0, 1, 0.0, false);
}

void FineSlider::mouseDown (const MouseEvent& e)
{
    popupClick = onPopup != nullptr && e.mods.isPopupMenu();
    if (popupClick) { onPopup(); return; }
    lastPos = virtualPos = e.position;
    Slider::mouseDown (e);
}

void FineSlider::mouseUp (const MouseEvent& e)
{
    if (popupClick) { popupClick = false; return; }
    Slider::mouseUp (e);
}

void FineSlider::mouseDoubleClick (const MouseEvent& e)
{
    if (onPopup != nullptr && e.mods.isPopupMenu()) return;   // a right double-click must not reset the knob
    Slider::mouseDoubleClick (e);
}

void FineSlider::mouseDrag (const MouseEvent& e)
{
    if (popupClick) return;
    // feed the slider a virtual mouse position that moves at 1/10 speed while the fine key is held
    const auto delta = e.position - lastPos;
    lastPos = e.position;
    virtualPos += isFine (e.mods) ? delta * fineRatio : delta;
    Slider::mouseDrag (e.withNewPosition (virtualPos));
}

//==============================================================================
Knob::Knob (String nameIn, bool bipolar) : name (std::move (nameIn))
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTooltip ("Drag to adjust; Cmd or Shift + drag for fine adjust; double-click for the default");
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (240);
    slider.getProperties().set ("bipolar", bipolar);
    slider.onValueChange = [this] { valueLabel.sync(); };
    addAndMakeVisible (slider);
    addAndMakeVisible (valueLabel);
    valueLabel.sync();
}

void Knob::resized()
{
    auto r = getLocalBounds();
    const int d = jmin (r.getWidth(), r.getHeight() - 38);
    slider.setBounds (Rectangle<int> (d, d).withCentre ({ r.getCentreX(), d / 2 }));
    valueLabel.setBounds (Rectangle<int> (jmin (110, r.getWidth() - 8), 18).withCentre ({ r.getCentreX(), slider.getBottom() + 26 }));
}

void Knob::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float top = (float) slider.getBottom();
    engraved (g, name, { r.getX(), top + 1.0f, r.getWidth(), 18.0f }, font (13.5f), 0.18f, Justification::centred);
}

void Knob::setMidiBadge (int cc, bool learning, bool blinkOn)
{
    if (cc == badgeCC && learning == badgeLearning && (! learning || blinkOn == badgeBlink)) return;
    badgeCC = cc; badgeLearning = learning; badgeBlink = blinkOn;
    repaint();
}

void Knob::paintOverChildren (Graphics& g)
{
    if (badgeCC < 0 && ! badgeLearning) return;
    const auto r = getLocalBounds().toFloat();
    const float x = r.getRight();
    if (badgeLearning)
    {
        drawLed (g, { x - 6.0f, 7.0f }, 3.6f, badgeBlink);
        engraved (g, "LEARN", { x - 52.0f, 1.0f, 40.0f, 12.0f }, font (10.0f), 0.1f, Justification::centredRight, col::amberHot);
    }
    else
        engraved (g, "CC " + String (badgeCC), { x - 52.0f, 1.0f, 50.0f, 12.0f }, font (10.0f), 0.1f, Justification::centredRight, col::amber.withAlpha (0.85f));
}

//==============================================================================
Fader::Fader()
{
    slider.setSliderStyle (Slider::LinearVertical);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (240);
    slider.onValueChange = [this] { valueLabel.sync(); };
    slider.setTooltip ("Output level. Cmd or Shift + drag for fine adjust; double-click for 0 dB");
    addAndMakeVisible (slider);
    addAndMakeVisible (valueLabel);
    addAndMakeVisible (clip);
    valueLabel.sync();
}

void Fader::setInputLevel (float peak)
{
    const float nl = std::isfinite (peak) ? jmax (0.0f, peak) : 0.0f;
    if (showInput && std::abs (nl - inLevel) > 0.0005f) { inLevel = nl; repaint (inArea.toNearestInt().expanded (6)); }
}

void Fader::setShowInput (bool s)
{
    if (s != showInput) { showInput = s; resized(); repaint(); }
}

ClipLamp::ClipLamp()
{
    setTooltip ("CLIP: lights when the output reached 0 dBFS before the safety limiter. Click to clear. "
                "SOFT CLIP in the top bar rounds such peaks off gently");
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void ClipLamp::setLit (bool l)
{
    if (l != lit) { lit = l; repaint(); }
}

void ClipLamp::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    if (lit)
    {
        g.setGradientFill (ColourGradient (col::red.withAlpha (0.5f), c.x, c.y, col::red.withAlpha (0.0f), c.x + 9.0f, c.y, true));
        g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);
        g.setColour (col::red);
    }
    else g.setColour (Colour (0xff3a201c));
    g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
    g.setColour (Colours::black.withAlpha (0.8f)); g.drawEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f, 1.0f);
}

void Fader::setLevel (float peak)
{
    // the processor already applies a time-based release, so just display it (no second decay here)
    const float nl = std::isfinite (peak) ? jmax (0.0f, peak) : 0.0f;
    if (std::abs (nl - level) > 0.0005f) { level = nl; repaint (meterArea.toNearestInt().expanded (6)); }
}

void Fader::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (40);
    inArea = {};
    if (showInput) inArea = r.removeFromLeft (12).toFloat().withTrimmedTop (16.0f).withTrimmedBottom (16.0f);
    slider.setBounds (r.removeFromLeft (r.getWidth() - 18).reduced (0, 4));
    meterArea = r.toFloat().withTrimmedTop (16.0f).withTrimmedBottom (16.0f);
    clip.setBounds (Rectangle<int> (16, 14).withCentre ({ roundToInt (meterArea.getCentreX()), roundToInt (meterArea.getY()) - 8 }));
    valueLabel.setBounds (getLocalBounds().removeFromBottom (22).reduced (2, 2));
}

void Fader::paint (Graphics& g)
{
    constexpr int dots = 26;
    const float db = Decibels::gainToDecibels (level, -60.0f);
    const float lit = jmap (db, -48.0f, 0.0f, 0.0f, (float) dots);
    const float step = meterArea.getHeight() / (float) dots;
    for (int i = 0; i < dots; ++i)
    {
        const float yy = meterArea.getBottom() - ((float) i + 0.5f) * step;
        const float cx = meterArea.getCentreX();
        const bool on = (float) i < lit;
        const auto c = i >= dots - 3 ? col::red : col::amber;
        if (on)
        {
            g.setColour (c.withAlpha (0.25f)); g.fillEllipse (cx - 5.0f, yy - 5.0f, 10.0f, 10.0f);
            g.setColour (c);
        }
        else g.setColour (Colour (0xff2b2622));
        g.fillEllipse (cx - 2.5f, yy - 2.5f, 5.0f, 5.0f);
    }
    if (showInput)   // slim input ladder: same scale as the output, smaller dots
    {
        const float lin = jmap (Decibels::gainToDecibels (inLevel, -60.0f), -48.0f, 0.0f, 0.0f, (float) dots);
        const float st = inArea.getHeight() / (float) dots;
        for (int i = 0; i < dots; ++i)
        {
            const float yy = inArea.getBottom() - ((float) i + 0.5f) * st, cx = inArea.getCentreX();
            const auto c = i >= dots - 3 ? col::red : col::amber;
            g.setColour ((float) i < lin ? c.withAlpha (0.9f) : Colour (0xff2b2622));
            g.fillEllipse (cx - 1.8f, yy - 1.8f, 3.6f, 3.6f);
        }
        g.setColour (col::dim); g.setFont (font (8.5f, true));
        g.drawText ("IN", Rectangle<float> (inArea.getX() - 4.0f, inArea.getY() - 15.0f, inArea.getWidth() + 8.0f, 12.0f), Justification::centred);
    }
    auto txt = getLocalBounds().removeFromBottom (40).toFloat();
    engraved (g, "OUTPUT", txt.removeFromTop (18.0f), font (12.5f), 0.15f, Justification::centred);
}
void drawPanel (Graphics& g, Rectangle<float> r, const String& title)
{
    g.setColour (Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (r, 10.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.35f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 14.0f, false));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r.translated (0.0f, 1.0f).reduced (0.5f), 10.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.85f)); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
    engraved (g, title, { r.getX() + 18.0f, r.getY() + 10.0f, r.getWidth() - 30.0f, 24.0f }, font (15.0f, true), 0.32f, Justification::centredLeft);
    g.setColour (col::amber.withAlpha (0.9f));
    g.fillRect (r.getX() + 19.0f, r.getY() + 36.0f, 18.0f, 2.0f);
}

void drawScrew (Graphics& g, Point<float> c, float angle)
{
    const float r = 5.5f;
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (c.x - r, c.y - r + 1.2f, r * 2, r * 2);
    g.setGradientFill (ColourGradient (Colour (0xffc9c6bf), c.x - r, c.y - r, Colour (0xff5d5a54), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colour (0xff2a2724));
    const auto d = Point<float> (std::cos (angle), std::sin (angle)) * (r * 0.75f);
    g.drawLine ({ c - d, c + d }, 1.6f);
}

void drawWalnut (Graphics& g, Rectangle<float> r, bool left, int seed, float screwTop, float screwBottom)
{
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());

    ColourGradient base (Colour (0xff4a2d19), r.getX(), r.getY(), Colour (0xff3a2212), r.getRight(), r.getY(), false);
    base.addColour (0.45, Colour (0xff5e3b22));
    g.setGradientFill (base); g.fillRect (r);

    Random rng (seed);
    struct Knot { float x, y, s; };
    Knot knots[2] = {
        { r.getX() + r.getWidth() * (0.3f + 0.4f * rng.nextFloat()), r.getY() + r.getHeight() * (0.18f + 0.2f * rng.nextFloat()), 5.0f + 4.0f * rng.nextFloat() },
        { r.getX() + r.getWidth() * (0.3f + 0.4f * rng.nextFloat()), r.getY() + r.getHeight() * (0.62f + 0.2f * rng.nextFloat()), 4.0f + 4.0f * rng.nextFloat() } };

    for (int bnd = 0; bnd < 8; ++bnd)
    {
        const float x0 = r.getX() + rng.nextFloat() * r.getWidth(), w = 3.0f + rng.nextFloat() * 10.0f;
        const float ph = rng.nextFloat() * 6.28f;
        Path p; p.startNewSubPath (x0, r.getY() - 5.0f);
        for (float yy = r.getY(); yy <= r.getBottom() + 5.0f; yy += 6.0f) p.lineTo (x0 + 3.5f * std::sin (yy * 0.008f + ph), yy);
        g.setColour ((rng.nextFloat() < 0.6f ? Colour (0xff221206) : Colour (0xff8a5e3a)).withAlpha (0.10f + 0.12f * rng.nextFloat()));
        g.strokePath (p, PathStrokeType (w));
    }

    for (int k = 0; k < 120; ++k)
    {
        const float x0 = r.getX() - 6.0f + rng.nextFloat() * (r.getWidth() + 12.0f);
        const float ph1 = rng.nextFloat() * 6.28f, ph2 = rng.nextFloat() * 6.28f;
        const float a1 = 1.5f + rng.nextFloat() * 3.0f, a2 = 0.3f + rng.nextFloat() * 0.9f;
        Path p; bool first = true;
        for (float yy = r.getY() - 4.0f; yy <= r.getBottom() + 4.0f; yy += 3.0f)
        {
            float xx = x0 + a1 * std::sin (yy * 0.0085f + ph1) + a2 * std::sin (yy * 0.05f + ph2);
            for (auto& kn : knots)
            {
                const float dy = yy - kn.y, dx = xx - kn.x;
                const float infl = std::exp (-(dy * dy) / (kn.s * kn.s * 10.0f));
                const float push = kn.s * 1.9f * infl / (1.0f + std::abs (dx) * 0.10f);
                xx += dx >= 0.0f ? push : -push;
            }
            if (first) p.startNewSubPath (xx, yy); else p.lineTo (xx, yy);
            first = false;
        }
        const bool dark = rng.nextFloat() < 0.78f;
        g.setColour (dark ? Colour (0xff1a0d05).withAlpha (0.12f + 0.30f * rng.nextFloat())
                          : Colour (0xff9a6c45).withAlpha (0.10f + 0.18f * rng.nextFloat()));
        g.strokePath (p, PathStrokeType (0.4f + rng.nextFloat() * 1.4f));
    }

    for (auto& kn : knots)
    {
        for (int ring = 4; ring >= 1; --ring)
        {
            const float s = kn.s * (0.35f + 0.28f * (float) ring);
            g.setColour (Colour (0xff140a03).withAlpha (0.15f + 0.06f * (float) (4 - ring)));
            g.drawEllipse (kn.x - s * 0.7f, kn.y - s * 1.4f, s * 1.4f, s * 2.8f, 0.9f);
        }
        ColourGradient kg (Colour (0xff120802).withAlpha (0.8f), kn.x, kn.y, Colour (0xff120802).withAlpha (0.0f), kn.x + kn.s * 0.6f, kn.y, true);
        g.setGradientFill (kg);
        g.fillEllipse (kn.x - kn.s * 0.6f, kn.y - kn.s * 1.0f, kn.s * 1.2f, kn.s * 2.0f);
    }

    for (int i = 0; i < 420; ++i)
    {
        const float px = r.getX() + rng.nextFloat() * r.getWidth(), py = r.getY() + rng.nextFloat() * r.getHeight();
        g.setColour (Colour (0xff100702).withAlpha (0.15f + 0.2f * rng.nextFloat()));
        g.fillRect (px, py, 0.7f, 1.5f + rng.nextFloat() * 3.0f);
    }

    // oiled sheen + edge shading
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), r.getX(), r.getY(), Colours::transparentWhite, r.getX(), r.getY() + r.getHeight() * 0.4f, false));
    g.fillRect (r);
    const float outerX = left ? r.getX() : r.getRight();
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.5f), outerX, 0.0f, Colours::transparentBlack, outerX + (left ? 18.0f : -18.0f), 0.0f, false));
    g.fillRect (r);
    const float innerX = left ? r.getRight() : r.getX();
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.3f), innerX, 0.0f, Colours::transparentBlack, innerX + (left ? -8.0f : 8.0f), 0.0f, false));
    g.fillRect (r);
    g.setColour (Colour (0x40ffe2c0));
    g.drawLine (innerX + (left ? -2.5f : 2.5f), r.getY(), innerX + (left ? -2.5f : 2.5f), r.getBottom(), 1.0f);
    g.setColour (Colour (0xcc000000));
    g.drawLine (innerX + (left ? -0.5f : 0.5f), r.getY(), innerX + (left ? -0.5f : 0.5f), r.getBottom(), 1.0f);

    drawScrew (g, { r.getCentreX(), r.getY() + 22.0f }, screwTop);
    drawScrew (g, { r.getCentreX(), r.getBottom() - 22.0f }, screwBottom);
}

//==============================================================================
ValueLabel::ValueLabel (Slider& s) : slider (s)
{
    setEditable (true, true, false);   // click (or double-click) the readout to type a value
    setJustificationType (Justification::centred);
    setFont (crsui::font (12.0f, true));
    setColour (Label::textColourId, col::amber.withAlpha (0.9f));
    setColour (Label::backgroundWhenEditingColourId, Colour (0xff0e0f10));
    setColour (Label::textWhenEditingColourId, col::amberHot);
    setColour (Label::outlineWhenEditingColourId, col::amber);
    setColour (TextEditor::highlightColourId, col::amber.withAlpha (0.35f));
    setColour (TextEditor::highlightedTextColourId, Colours::white);
    setColour (CaretComponent::caretColourId, col::amberHot);
    setTooltip ("Click to type a value");
    accepts = [] (const String& t)
    {
        return t.containsAnyOf ("0123456789") || t.containsIgnoreCase ("flat")
            || t.containsIgnoreCase ("delay") || t.containsIgnoreCase ("reverb");
    };
    onTextChange = [this]
    {
        const auto t = getText().trim();
        if (t.isNotEmpty() && (! accepts || accepts (t)))
            slider.setValue (slider.getValueFromText (t), sendNotificationSync);
        sync();
    };
}

TextEditor* ValueLabel::createEditorComponent()
{
    auto* ed = Label::createEditorComponent();
    ed->setJustification (Justification::centred);
    ed->setFont (crsui::font (13.0f, true));
    ed->setColour (TextEditor::backgroundColourId, Colour (0xff0e0f10));
    ed->setColour (TextEditor::textColourId, col::amberHot);
    ed->setColour (TextEditor::outlineColourId, col::amber);
    ed->setColour (TextEditor::focusedOutlineColourId, col::amber);
    ed->setColour (TextEditor::highlightColourId, col::amber.withAlpha (0.35f));
    ed->setColour (TextEditor::highlightedTextColourId, Colours::white);
    ed->setColour (CaretComponent::caretColourId, col::amberHot);
    ed->setIndents (2, 1);
    return ed;
}

void ValueLabel::sync()
{
    if (! isBeingEdited())
        setText (slider.getTextFromValue (slider.getValue()), dontSendNotification);
}

//==============================================================================
void LNF::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    auto key = b.getLocalBounds().toFloat().reduced (1.0f);
    Path kp; kp.addRoundedRectangle (key, 4.0f);
    DropShadow (Colours::black.withAlpha (0.6f), 5, { 0, 2 }).drawForPath (g, kp);
    g.setGradientFill (ColourGradient (Colour (down ? 0xff1d1e20 : (highlighted ? 0xff3a3c40 : 0xff2e3034)), key.getX(), key.getY(),
                                       Colour (0xff151618), key.getX(), key.getBottom(), false));
    g.fillPath (kp);
    g.setColour (Colours::black); g.drawRoundedRectangle (key, 4.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.10f)); g.drawHorizontalLine (roundToInt (key.getY() + 1.5f), key.getX() + 3.0f, key.getRight() - 3.0f);
    if (b.getToggleState())   // latched selector key: amber rim + lit LED (narrow keys: rim only)
    {
        g.setColour (col::amber.withAlpha (0.55f)); g.drawRoundedRectangle (key.reduced (0.5f), 4.0f, 1.0f);
        if (! (bool) b.getProperties().getWithDefault ("noLed", false))
            drawLed (g, { key.getX() + 11.0f, key.getCentreY() }, 3.0f, true);
    }
    else if ((bool) b.getProperties().getWithDefault ("ledKey", false))   // on/off key: dark LED while off
        drawLed (g, { key.getX() + 11.0f, key.getCentreY() }, 3.0f, false);
}

void LNF::drawButtonText (Graphics& g, TextButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    if ((bool) b.getProperties().getWithDefault ("ledKey", false)) r.removeFromLeft (14.0f);   // room for the LED
    const auto c = ! b.isEnabled() ? col::dim.withAlpha (0.45f) : (highlighted || b.getToggleState() ? col::amber : col::engrave);
    engraved (g, b.getButtonText(), r, font (10.5f, true), 0.3f, Justification::centred, c);
}

//==============================================================================
void drawFaceplate (Graphics& g, int w, int h)
{
    const auto full = Rectangle<float> (0, 0, (float) w, (float) h);
    g.setGradientFill (ColourGradient (col::plateTop, 0, 0, col::plateBot, 0, (float) h, false));
    g.fillRect (full);
    Random rng (7);   // fixed seed: identical brushed texture on every Cold Rock plugin
    for (float yy = 0.0f; yy < (float) h; yy += 0.5f)
    {
        const float v = rng.nextFloat();
        g.setColour (v > 0.5f ? Colours::white.withAlpha ((v - 0.5f) * 0.05f) : Colours::black.withAlpha ((0.5f - v) * 0.10f));
        g.fillRect (0.0f, yy, (float) w, 0.5f);
    }
    for (int i = 0; i < 900; ++i)
    {
        const float xx = rng.nextFloat() * (float) w, yy = rng.nextFloat() * (float) h, len = 30.0f + rng.nextFloat() * 260.0f;
        g.setColour (rng.nextBool() ? Colours::white.withAlpha (0.02f + 0.03f * rng.nextFloat()) : Colours::black.withAlpha (0.04f + 0.05f * rng.nextFloat()));
        g.fillRect (xx, yy, len, 0.5f);
    }
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.05f), (float) w * 0.5f, 0.0f, Colours::transparentWhite, (float) w * 0.5f, (float) h * 0.5f, false));
    g.fillRect (full);
    g.setGradientFill (ColourGradient (Colours::transparentBlack, (float) w * 0.5f, (float) h * 0.45f, Colours::black.withAlpha (0.35f), 0.0f, 0.0f, true));
    g.fillRect (full);
}

void drawBrand (Graphics& g, int w, int h, int wood, const String& product, const String& subtitle,
               const String& version, bool presetLabel)
{
    const float bx = (float) w * 0.53f, bw = (float) (w - wood - 18) - bx;
    engraved (g, "COLD ROCK SOFTWARE", { bx, 16.0f, bw, 16.0f }, font (12.0f, true), 0.34f, Justification::centredRight, col::dim);
    engraved (g, product, { bx, 28.0f, bw, 48.0f }, font (44.0f, true), 0.02f, Justification::centredRight, Colour (0xffe4e5e8));
    engraved (g, subtitle, { bx, 75.0f, bw - 18.0f, 16.0f }, font (13.0f, true), 0.30f, Justification::centredRight, col::amber);   // model number
    drawLed (g, { bx + bw - 4.0f, 83.0f }, 3.0f, true);
    if (presetLabel)
        engraved (g, "PRESET", { (float) wood + 20.0f, 22.0f, 200.0f, 16.0f }, font (11.0f, true), 0.32f, Justification::centredLeft, col::dim);
    juce::ignoreUnused (version, h);   // version is shown only in the ABOUT overlay
}

void drawWoodCheeks (Graphics& g, int w, int h, int wood, const float* screwAngles4)
{
    for (bool left : { true, false })
    {
        const float x0 = left ? (float) wood : (float) (w - wood);
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), x0, 0.0f, Colours::transparentBlack, x0 + (left ? 18.0f : -18.0f), 0.0f, false));
        g.fillRect (left ? Rectangle<float> (x0, 0, 18, (float) h) : Rectangle<float> (x0 - 18, 0, 18, (float) h));
    }
    drawWalnut (g, { 0.0f, 0.0f, (float) wood, (float) h }, true, 3, screwAngles4[0], screwAngles4[1]);
    drawWalnut (g, { (float) (w - wood), 0.0f, (float) wood, (float) h }, false, 11, screwAngles4[2], screwAngles4[3]);
}

void randomScrewAngles (float* out, int n)
{
    // Seeded from the clock: every editor instance gets new slots. Slots are 180-degree symmetric, so angles
    // live in [0, pi); each screw is kept at least ~25 degrees away from every other one so none look aligned.
    Random r;
    r.setSeedRandomly();
    const float pi = MathConstants<float>::pi, minGap = pi * 25.0f / 180.0f;
    for (int i = 0; i < n; ++i)
    {
        for (int attempt = 0; attempt < 200; ++attempt)
        {
            out[i] = r.nextFloat() * pi;
            bool ok = true;
            for (int j = 0; j < i && ok; ++j)
            {
                const float d = std::abs (out[i] - out[j]);
                ok = jmin (d, pi - d) >= minGap;
            }
            if (ok) break;
        }
    }
}

//==============================================================================
void drawCard (Graphics& g, Rectangle<float> card)
{
    Path cp; cp.addRoundedRectangle (card, 12.0f);
    DropShadow (Colours::black.withAlpha (0.9f), 30, { 0, 10 }).drawForPath (g, cp);
    g.setGradientFill (ColourGradient (Colour (0xff34363a), card.getX(), card.getY(), Colour (0xff1a1b1e), card.getX(), card.getBottom(), false));
    g.fillPath (cp);
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (cp);
        Random rng (21);
        for (float yy = card.getY(); yy < card.getBottom(); yy += 0.5f)
        {
            const float v = rng.nextFloat();
            g.setColour (v > 0.5f ? Colours::white.withAlpha ((v - 0.5f) * 0.04f) : Colours::black.withAlpha ((0.5f - v) * 0.08f));
            g.fillRect (card.getX(), yy, card.getWidth(), 0.5f);
        }
    }
    g.setColour (Colours::black); g.drawRoundedRectangle (card, 12.0f, 1.2f);
    g.setColour (Colours::white.withAlpha (0.10f)); g.drawRoundedRectangle (card.reduced (1.5f), 11.0f, 1.0f);
}

void CloseKey::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto x = getLocalBounds().toFloat();
    g.setColour (Colour (down ? 0xff141517 : (highlighted ? 0xff2a2c30 : 0xff1c1d20))); g.fillRoundedRectangle (x, 4.0f);
    g.setColour (Colours::black); g.drawRoundedRectangle (x, 4.0f, 1.0f);
    g.setColour (highlighted ? col::amber : col::engrave);
    g.drawLine (x.getX() + 8, x.getY() + 8, x.getRight() - 8, x.getBottom() - 8, 1.8f);
    g.drawLine (x.getRight() - 8, x.getY() + 8, x.getX() + 8, x.getBottom() - 8, 1.8f);
}

LinkKey::LinkKey (const String& text, const String& u) : Button (text), url (u)
{
    setTooltip ("Open " + u + " in your browser");
    setMouseCursor (MouseCursor::PointingHandCursor);
    setWantsKeyboardFocus (false);
}

void LinkKey::clicked()
{
    URL (url).launchInDefaultBrowser();
}

void LinkKey::paintButton (Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat();
    const auto f = font (13.0f, true).withExtraKerningFactor (0.08f);
    const auto c = down ? col::amber : (highlighted ? col::amberHot : col::amber);
    g.setColour (c); g.setFont (f);
    g.drawText (getButtonText(), b, Justification::centred);
    GlyphArrangement ga; ga.addLineOfText (f, getButtonText(), 0.0f, 0.0f);
    const float tw = ga.getBoundingBox (0, -1, true).getWidth();
    g.setColour (c.withAlpha (highlighted ? 0.9f : 0.35f));   // hairline underline, brighter on hover
    g.fillRect (Rectangle<float> (tw, 1.0f).withCentre ({ b.getCentreX(), b.getBottom() - 2.0f }));
}

AboutOverlay::AboutOverlay()
{
    setWantsKeyboardFocus (true);
    closeKey.onClick = [this] { if (onClose) onClose(); else setVisible (false); };
    addAndMakeVisible (closeKey);
    addAndMakeVisible (siteLink);
}

void AboutOverlay::resized()
{
    const auto card = cardBounds();
    closeKey.setBounds (Rectangle<float> (26.0f, 26.0f).withPosition (card.getRight() - 40.0f, card.getY() + 14.0f).toNearestInt());
    // same rows as paint(): the link sits between the formats line and the copyright
    siteLink.setBounds (Rectangle<float> (220.0f, 22.0f).withCentre ({ card.getCentreX(), card.getY() + 26.0f + 252.0f + 11.0f }).toNearestInt());
}

bool AboutOverlay::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { closeKey.triggerClick(); return true; }
    return false;
}

void AboutOverlay::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.66f));
    auto card = cardBounds();
    drawCard (g, card);

    auto r = card.reduced (34.0f, 26.0f);
    drawLed (g, { r.getX() + 4.0f, r.getY() + 8.0f }, 3.0f, true);
    engraved (g, "COLD ROCK SOFTWARE", r.withHeight (16.0f).withTrimmedLeft (16.0f), font (11.5f, true), 0.34f, Justification::centredLeft, col::dim);

    r.removeFromTop (30.0f);
    engraved (g, product, r.removeFromTop (60.0f), font (56.0f, true), 0.02f, Justification::centred, Colour (0xffe8e9ec));
    engraved (g, (model.isNotEmpty() ? "MODEL " + model + "   " + String::charToString ((juce_wchar) 0x00b7) + "   " : String()) + "by Cold Rock Software", r.removeFromTop (22.0f), font (15.0f, true), 0.12f, Justification::centred, col::dim);
    r.removeFromTop (6.0f);
    g.setColour (col::amber); g.setFont (font (13.0f, true).withExtraKerningFactor (0.12f));
    g.drawText ("VERSION " + version + "   " + String::charToString ((juce_wchar) 0x00b7) + "   BUILT " + buildDate.toUpperCase(), r.removeFromTop (20.0f), Justification::centred);
    r.removeFromTop (10.0f);
    g.setColour (col::amber.withAlpha (0.8f));
    g.fillRect (Rectangle<float> (60.0f, 2.0f).withCentre ({ r.getCentreX(), r.getY() }));
    r.removeFromTop (12.0f);
    g.setColour (col::engrave); g.setFont (font (13.5f, false));
    g.drawFittedText (description, r.removeFromTop (60.0f).toNearestInt(), Justification::centred, 4, 1.0f);
    r.removeFromTop (6.0f);
    g.setColour (col::dim); g.setFont (font (12.0f, true));
    g.drawText (formats, r.removeFromTop (18.0f), Justification::centred);
    r.removeFromTop (34.0f);   // website link row (the LinkKey child, see resized): 8 gap + 22 link + 4 gap
    g.setColour (col::dim);
    g.setFont (font (11.5f, false));
    g.drawText (String (CharPointer_UTF8 ("\xc2\xa9")) + " 2026 Cold Rock Software. All rights reserved.", r.removeFromTop (18.0f), Justification::centred);
}
} // namespace crsui
