#include "ParticleStage.h"
#include "ParticleBoxProcessor.h"
#include "../Shared/ColdRockUI.h"

using namespace juce;

ParticleStage::ParticleStage (ParticleBoxProcessor& p) : proc (p)
{
    setTooltip ("Waveform of the active source. Glowing dots are the live grains. Drop a WAV, AIFF or FLAC file here, or use LOAD.");
    for (auto* b : { &loadBtn, &clearBtn })
    {
        b->setLookAndFeel (&getLookAndFeel());
        addAndMakeVisible (*b);
    }
    loadBtn.setTooltip ("Load a WAV, AIFF or FLAC file as the source");
    clearBtn.setTooltip ("Remove the loaded user file and return to the built-in source");
    loadBtn.onClick = [this] { chooseFile(); };
    clearBtn.onClick = [this]
    {
        proc.clearUserSample();
        if (onStatus) onStatus ("User file removed", false);
        rebuildWaveform();
    };
    peakHi.assign (kBins, 0.0f); peakLo.assign (kBins, 0.0f);
    rebuildWaveform();
    startTimerHz (30);
}

ParticleStage::~ParticleStage()
{
    stopTimer();
    loadBtn.setLookAndFeel (nullptr);
    clearBtn.setLookAndFeel (nullptr);
}

bool ParticleStage::isAudioFile (const String& f)
{
    const auto e = File (f).getFileExtension().toLowerCase();
    return e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac";
}

void ParticleStage::resized()
{
    auto r = getLocalBounds().toFloat().reduced (8.0f, 7.0f);
    infoArea = r.removeFromRight (196.0f);
    r.removeFromRight (8.0f);
    waveArea = r;
    auto keys = infoArea.toNearestInt().removeFromBottom (26);
    loadBtn.setBounds (keys.removeFromLeft (88));
    keys.removeFromLeft (8);
    clearBtn.setBounds (keys.removeFromLeft (88));
}

void ParticleStage::rebuildWaveform()
{
    const pb::Sample* s = proc.activeSource();
    seenSerial = proc.sourceSerial();
    seenSource = (int) (proc.param ("source") + 0.5f);
    std::fill (peakHi.begin(), peakHi.end(), 0.0f);
    std::fill (peakLo.begin(), peakLo.end(), 0.0f);
    if (s == nullptr || s->length() < 2) return;
    const int n = s->length();
    for (int b = 0; b < kBins; ++b)
    {
        const int a0 = (int) ((int64) b * n / kBins), a1 = std::max (a0 + 1, (int) ((int64) (b + 1) * n / kBins));
        float hi = -1.0f, lo = 1.0f;
        for (int i = a0; i < a1 && i < n; ++i)
        {
            const float v = 0.5f * (s->l[(size_t) i] + s->r[(size_t) i]);
            hi = std::max (hi, v); lo = std::min (lo, v);
        }
        peakHi[(size_t) b] = hi; peakLo[(size_t) b] = lo;
    }
}

void ParticleStage::update()
{
    if (seenSerial != proc.sourceSerial() || seenSource != (int) (proc.param ("source") + 0.5f)) rebuildWaveform();
    const int c = std::min (pb::kVisGrains, proc.vis.count.load (std::memory_order_acquire));
    for (int i = 0; i < c; ++i)
    {
        grainPos[i] = proc.vis.pos[i].load (std::memory_order_relaxed);
        grainAmp[i] = proc.vis.amp[i].load (std::memory_order_relaxed);
    }
    grainCount = c;
    scanShown = proc.vis.scanPos.load (std::memory_order_relaxed);
    for (int v = 0; v < pb::kMaxVoices; ++v)
    {
        const float t = proc.voiceLevelUI[v].load();
        voiceShown[v] = t > voiceShown[v] ? t : voiceShown[v] * 0.8f;
    }
    repaint();
}

void ParticleStage::paint (Graphics& g)
{
    using namespace crsui;
    const auto full = getLocalBounds().toFloat();
    // recessed dark display
    g.setColour (Colour (0xff0b0c0d));
    g.fillRoundedRectangle (full, 6.0f);
    g.setGradientFill (ColourGradient (Colour (0xff15120d), full.getCentreX(), full.getY(), Colour (0xff0a0a0b), full.getCentreX(), full.getBottom(), false));
    g.fillRoundedRectangle (full.reduced (2.0f), 5.0f);

    const auto w = waveArea;
    // grid
    g.setColour (col::amber.withAlpha (0.08f));
    for (int k = 1; k < 8; ++k) { const float x = w.getX() + w.getWidth() * (float) k / 8.0f; g.drawVerticalLine ((int) x, w.getY(), w.getBottom()); }
    const float mid = w.getCentreY();
    g.setColour (col::amber.withAlpha (0.18f));
    g.drawHorizontalLine ((int) mid, w.getX(), w.getRight());

    // waveform (filled min/max), clipped to its own area
    g.saveState();
    g.reduceClipRegion (w.toNearestInt());
    Path top, fill;
    const float halfH = w.getHeight() * 0.44f;
    for (int b = 0; b < kBins; ++b)
    {
        const float x = w.getX() + w.getWidth() * ((float) b + 0.5f) / (float) kBins;
        const float y = mid - peakHi[(size_t) b] * halfH;
        if (b == 0) top.startNewSubPath (x, y); else top.lineTo (x, y);
    }
    fill = top;
    for (int b = kBins - 1; b >= 0; --b)
    {
        const float x = w.getX() + w.getWidth() * ((float) b + 0.5f) / (float) kBins;
        fill.lineTo (x, mid - peakLo[(size_t) b] * halfH);
    }
    fill.closeSubPath();
    g.setColour (col::amber.withAlpha (0.22f));
    g.fillPath (fill);
    g.setColour (col::amber.withAlpha (0.75f));
    g.strokePath (top, PathStrokeType (1.1f));

    // scan position marker
    {
        const float x = w.getX() + w.getWidth() * jlimit (0.0f, 1.0f, scanShown);
        g.setColour (col::amberHot.withAlpha (0.35f));
        g.drawLine (x, w.getY() + 2.0f, x, w.getBottom() - 2.0f, 1.0f);
    }

    // live grains
    for (int i = 0; i < grainCount; ++i)
    {
        const float x = w.getX() + w.getWidth() * jlimit (0.0f, 1.0f, grainPos[i]);
        const float a = jlimit (0.0f, 1.0f, grainAmp[i]);
        if (a < 0.01f) continue;
        const int b = jlimit (0, kBins - 1, (int) (grainPos[i] * (float) kBins));
        const float y = mid - 0.5f * (peakHi[(size_t) b] + peakLo[(size_t) b]) * halfH;
        const float rad = 2.2f + 2.4f * a;
        g.setColour (col::amber.withAlpha (0.10f + 0.18f * a)); g.fillEllipse (x - rad * 3.0f, y - rad * 3.0f, rad * 6.0f, rad * 6.0f);
        g.setColour (col::amber.withAlpha (0.25f + 0.35f * a)); g.fillEllipse (x - rad * 1.7f, y - rad * 1.7f, rad * 3.4f, rad * 3.4f);
        g.setColour (col::amberHot.withAlpha (0.55f + 0.45f * a)); g.fillEllipse (x - rad, y - rad, rad * 2.0f, rad * 2.0f);
        g.setColour (Colours::white.withAlpha (0.6f * a)); g.fillEllipse (x - rad * 0.35f, y - rad * 0.35f, rad * 0.7f, rad * 0.7f);
    }

    g.restoreState();

    // drop hint only while a file is dragged over the display
    if (dragging || hover)
    {
        g.setColour (col::amber.withAlpha (dragging ? 0.9f : 0.45f));
        float dash[] = { 6.0f, 5.0f };
        Path rr; rr.addRoundedRectangle (full.reduced (4.0f), 5.0f);
        Path dashed; PathStrokeType (1.6f).createDashedStroke (dashed, rr, dash, 2);
        g.fillPath (dashed);
        if (dragging)
        {
            g.setColour (Colour (0xcc0b0c0d)); g.fillRoundedRectangle (w.reduced (w.getWidth() * 0.25f, w.getHeight() * 0.3f), 6.0f);
            g.setColour (col::amberHot); g.setFont (font (18.0f, true));
            g.drawText ("DROP WAV / AIFF / FLAC", w, Justification::centred);
        }
    }

    // info column
    auto info = infoArea;
    engraved (g, "SOURCE", info.removeFromTop (16.0f), font (10.5f, true), 0.3f, Justification::centredLeft, col::dim);
    const int idx = proc.activeSourceIndex();
    String name = idx == pb::kUserSource ? proc.userSampleName().upToLastOccurrenceOf (".", false, false).toUpperCase() : pb::sourceNames()[idx];
    if (name.isEmpty()) name = "USER FILE";
    auto nameBox = info.removeFromTop (28.0f);
    g.setColour (Colour (0xff08090a)); g.fillRoundedRectangle (nameBox, 4.0f);
    g.setColour (Colours::white.withAlpha (0.07f)); g.drawRoundedRectangle (nameBox.translated (0, 1), 4.0f, 1.0f);
    g.setColour (col::amber); g.setFont (font (name.length() > 16 ? 12.0f : 15.0f, true));
    g.drawText (name, nameBox.reduced (8.0f, 0.0f), Justification::centredLeft, true);
    info.removeFromTop (6.0f);
    String sub;
    if (proc.userSampleMissing() && (int) (proc.param ("source") + 0.5f) == pb::kUserSource)
        sub = "FILE MISSING - " + String (pb::sourceNames()[idx]);
    else if (idx == pb::kUserSource)
    {
        const auto* s = proc.activeSource();
        sub = "USER  " + String (s->length() / s->rate, 2) + " s";
    }
    else sub = "BUILT-IN  " + String (idx + 1) + " / " + String (pb::kNumSources);
    g.setColour (proc.userSampleMissing() ? col::red : col::dim);
    g.setFont (font (11.0f, true));
    g.drawText (sub, info.removeFromTop (14.0f), Justification::centredLeft, true);

    // voice LEDs
    info.removeFromTop (4.0f);
    auto leds = info.removeFromTop (14.0f);
    engraved (g, "VOICES", leds.removeFromLeft (52.0f), font (10.0f, true), 0.25f, Justification::centredLeft, col::dim);
    for (int v = 0; v < pb::kMaxVoices; ++v)
    {
        const float x = leds.getX() + 8.0f + (float) v * 13.0f;
        drawLed (g, { x, leds.getCentreY() }, 3.6f, voiceShown[v] > 0.01f);
    }

    g.setColour (Colour (0xff050506)); g.drawRoundedRectangle (full.reduced (0.5f), 6.0f, 1.5f);
    g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (full.reduced (1.5f).translated (0, 1), 6.0f, 1.0f);
}

bool ParticleStage::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files) if (isAudioFile (f)) return true;
    return false;
}
void ParticleStage::fileDragEnter (const StringArray&, int, int) { dragging = true; repaint(); }
void ParticleStage::fileDragExit (const StringArray&) { dragging = false; repaint(); }
void ParticleStage::filesDropped (const StringArray& files, int, int)
{
    dragging = false;
    for (auto& f : files) if (isAudioFile (f)) { loadFile (File (f)); break; }
    repaint();
}

void ParticleStage::loadFile (const File& f)
{
    String err;
    if (proc.loadUserSample (f, err)) { if (onStatus) onStatus ("Loaded " + f.getFileName(), false); }
    else if (onStatus) onStatus (err, true);
    rebuildWaveform();
    repaint();
}

void ParticleStage::chooseFile()
{
    chooser = std::make_unique<FileChooser> ("Load a source sample", File(), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile()) loadFile (f);
    });
}
