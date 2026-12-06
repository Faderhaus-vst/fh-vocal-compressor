#include "PluginEditor.h"

using namespace juce;
namespace m = ds::aluMetrics;

//==============================================================================
// Mulde mit gecachtem Grund (wie pb::Display im FH Kit)

void WellDisplay::setLook (bool isDark, Colour pluginColour)
{
    if (isDark == dark && pluginColour == lookColour && background.isValid())
        return;
    dark = isDark;
    lookColour = pluginColour;
    background = {};
    repaint();
}

void WellDisplay::paint (Graphics& g)
{
    const auto& t = theme();
    const auto well = getLocalBounds().toFloat();
    const float radius = m::displayRadius;
    const float scale = ds::alu::pixelScale (g);

    if (background.isNull() || cachedScale != scale)
    {
        const int w = roundToInt ((float) getWidth() * scale), h = roundToInt ((float) getHeight() * scale);
        background = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
        overlay = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
        {
            Graphics bg (background);
            bg.addTransform (AffineTransform::scale (scale));
            ds::alu::drawWellBase (bg, well, radius, t);
            Path clip;
            clip.addRoundedRectangle (well, radius);
            bg.reduceClipRegion (clip);
            paintBackground (bg, well, t, lookColour);
        }
        {
            Graphics ov (overlay);
            ov.addTransform (AffineTransform::scale (scale));
            ds::alu::drawWellOverlay (ov, well, radius, t);
            ds::alu::drawGlass (ov, well, radius);
        }
        cachedScale = scale;
    }

    g.setOpacity (1.0f);
    g.drawImage (background, well);
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (well, radius);
        g.reduceClipRegion (clip);
        paintContent (g, well, t, lookColour);
    }
    g.setOpacity (1.0f);
    g.drawImage (overlay, well);
}

//==============================================================================
void MeterDisplay::push (Index index, float value, double dt)
{
    // schnell rauf, langsam runter (~20 dB/s); Haltewert 1,5 s
    // (bei Gain Reduction: größer = mehr Dämpfung, gleiche Logik)
    auto& mt = meters[(size_t) index];
    const float fall = (float) (20.0 * dt);

    mt.shown = value > mt.shown ? value : jmax (value, mt.shown - fall);

    if (value >= mt.hold)                 { mt.hold = value; mt.holdAge = 0.0; }
    else if ((mt.holdAge += dt) > 1.5)    mt.hold = jmax (value, mt.hold - fall);

    repaint();
}

void MeterDisplay::setThresholdDb (float db)
{
    if (db != thresholdDb)
    {
        thresholdDb = db;
        repaint();
    }
}

Rectangle<float> MeterDisplay::barArea (int index) const
{
    // links 26 px Skala, dann drei gleich breite Spalten mit je einer 12 px breiten Schiene (7b)
    auto r = getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (12.0f).withTrimmedBottom (24.0f);
    r.removeFromLeft (26.0f);
    const float colW = r.getWidth() / 3.0f;
    return { r.getX() + colW * (float) index + (colW - 12.0f) * 0.5f, r.getY(), 12.0f, r.getHeight() };
}

float MeterDisplay::levelProportion (int index, float value) const
{
    if (index == gr)
        return jlimit (0.0f, 1.0f, value / maxReductionDb);
    return jlimit (0.0f, 1.0f, (value - minDb) / (0.0f - minDb));
}

void MeterDisplay::paintBackground (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour)
{
    const auto bar = barArea (in);

    // Skala in dBFS links, Rasterlinien über die Pegelmeter
    g.setFont (ds::alu::font (10.0f, ds::Weight::regular, true));
    for (float db = 0.0f; db >= minDb; db -= 12.0f)
    {
        const float y = bar.getBottom() - bar.getHeight() * levelProportion (in, db);
        g.setColour (db == 0.0f ? t.gridStrong : t.grid);
        g.fillRect (Rectangle<float> (bar.getX() - 6.0f, y, barArea (out).getRight() - bar.getX() + 12.0f, 1.0f));
        g.setColour (t.scale);
        g.drawText (ds::alu::withRealMinus (String (roundToInt (db))),
                    Rectangle<float> (8.0f, y - 6.0f, 22.0f, 12.0f), Justification::centredRight, false);
    }

    g.setFont (ds::alu::font (10.0f));
    for (auto [index, name] : { std::pair<int, const char*> { in, "IN" }, { gr, "GR" }, { out, "OUT" } })
    {
        const auto b = barArea (index);
        g.setColour (t.scale);
        g.drawText (name, Rectangle<float> (b.getCentreX() - 20.0f, b.getBottom() + 6.0f, 40.0f, 12.0f), Justification::centred, false);
    }
}

void MeterDisplay::paintContent (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc)
{
    for (int i = 0; i < 3; ++i)
    {
        const auto b = barArea (i);
        const auto& mt = meters[(size_t) i];
        const bool reductionMeter = i == gr;

        // Pegel: LED-Peak mit Hold (grün bis 75 %, gelb bis 88 %, rot darüber); GR von oben in pc mit Hold (§6.11, 7b)
        if (reductionMeter)
            ds::alu::drawReductionBar (g, b, levelProportion (i, mt.shown), levelProportion (i, mt.hold), pc, t);
        else
            ds::alu::drawLevelBar (g, b, levelProportion (i, mt.shown), mt.hold > minDb ? levelProportion (i, mt.hold) : -1.0f, t);
    }

    // Threshold-Linie am Eingang
    const auto b = barArea (in);
    const float y = b.getBottom() - b.getHeight() * levelProportion (in, thresholdDb);
    Path line;
    line.addRectangle (b.getX() - 5.0f, y - 1.0f, b.getWidth() + 10.0f, 2.0f);
    ds::alu::fillGlow (g, line, pc, 2.0f);
}

//==============================================================================
void LevelHistory::push (float inputDb, float outputDb, float reductionDb)
{
    input[(size_t) writePos] = inputDb;
    output[(size_t) writePos] = outputDb;
    reduction[(size_t) writePos] = reductionDb;
    writePos = (writePos + 1) % length;
    repaint();
}

void LevelHistory::setThresholdDb (float db)
{
    if (db != thresholdDb)
    {
        thresholdDb = db;
        repaint();
    }
}

Rectangle<float> LevelHistory::plotArea() const
{
    // links Platz für die Skala, unten für die Legende
    return getLocalBounds().toFloat().withTrimmedLeft (40.0f).withTrimmedRight (8.0f).withTrimmedTop (10.0f).withTrimmedBottom (24.0f);
}

float LevelHistory::yForLevel (float db) const
{
    const auto b = plotArea();
    return b.getY() + b.getHeight() * jlimit (0.0f, 1.0f, (topDb - db) / (topDb - bottomDb));
}

float LevelHistory::yForReduction (float db) const
{
    const auto b = plotArea();
    return b.getY() + b.getHeight() * jlimit (0.0f, 1.0f, db / (topDb - bottomDb));
}

void LevelHistory::paintBackground (Graphics& g, Rectangle<float> well, const ds::AluTheme& t, Colour pc)
{
    const auto b = plotArea();

    // Raster: 0 dB als Hauptlinie, sonst alle 12 dB
    g.setFont (ds::alu::scaleFont());
    for (float db = 0.0f; db > bottomDb; db -= 12.0f)
    {
        const float y = yForLevel (db);
        g.setColour (db == 0.0f ? t.gridStrong : t.grid);
        g.fillRect (Rectangle<float> (b.getX(), y, b.getWidth(), 1.0f));
        g.setColour (t.scale);
        g.drawText (ds::alu::withRealMinus (String (roundToInt (db))),
                    Rectangle<float> (well.getX() + 4.0f, y - 6.0f, 30.0f, 13.0f), Justification::centredRight, false);
    }

    // Legende unten rechts: Fläche + Name
    auto legend = well.reduced (12.0f, 0.0f).removeFromBottom (22.0f);
    g.setFont (ds::alu::font (10.0f));
    for (auto [key, colour] : { std::pair<const char*, Colour> { "label.gainReduction", pc },
                                std::pair<const char*, Colour> { "label.output", t.readout },
                                std::pair<const char*, Colour> { "label.input", t.readout.withAlpha (0.25f) } })
    {
        const auto label = ds::alu::upper (pb::tr (key));
        const auto w = GlyphArrangement::getStringWidth (g.getCurrentFont(), label);
        g.setColour (t.scale);
        g.drawText (label, legend.removeFromRight (w + 2.0f), Justification::centredRight, false);
        g.setColour (colour);
        g.fillRoundedRectangle (legend.removeFromRight (14.0f).withSizeKeepingCentre (8.0f, 8.0f), 2.0f);
        legend.removeFromRight (14.0f);
    }
}

void LevelHistory::paintContent (Graphics& g, Rectangle<float>, const ds::AluTheme& t, Colour pc)
{
    const auto b = plotArea();
    const auto xFor = [&b] (int i) { return b.getX() + b.getWidth() * (float) i / (float) (length - 1); };
    const auto at = [this] (const std::array<float, length>& a, int i) { return a[(size_t) ((writePos + i) % length)]; };

    Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (b.toNearestInt());

    // Fläche von unten bis zum Pegel
    const auto levelPath = [&] (const std::array<float, length>& a, Path& line)
    {
        Path p;
        p.startNewSubPath (b.getX(), b.getBottom());
        for (int i = 0; i < length; ++i)
        {
            const float y = yForLevel (at (a, i));
            p.lineTo (xFor (i), y);
            if (i == 0) line.startNewSubPath (xFor (i), y);
            else        line.lineTo (xFor (i), y);
        }
        p.lineTo (b.getRight(), b.getBottom());
        p.closeSubPath();
        return p;
    };

    // Eingang: Referenz, weiß 8 %
    Path inLine;
    g.setColour (t.reference);
    g.fillPath (levelPath (input, inLine));

    // Ausgang (mit Makeup): davor, hell (readout)
    Path outLine;
    const auto outArea = levelPath (output, outLine);
    g.setColour (t.readout.withAlpha (0.10f));
    g.fillPath (outArea);
    g.setColour (t.readout.withAlpha (0.85f));
    g.strokePath (outLine, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));

    // Gain Reduction von oben in pc
    Path grArea, grLine;
    grArea.startNewSubPath (b.getX(), b.getY());
    for (int i = 0; i < length; ++i)
    {
        const float y = yForReduction (at (reduction, i));
        grArea.lineTo (xFor (i), y);
        if (i == 0) grLine.startNewSubPath (xFor (i), y);
        else        grLine.lineTo (xFor (i), y);
    }
    grArea.lineTo (b.getRight(), b.getY());
    grArea.closeSubPath();
    g.setColour (pc.withAlpha (0.2f));
    g.fillPath (grArea);
    ds::alu::strokeGlow (g, grLine, pc, 2.0f, 2.2f);

    // Threshold: gestrichelt in pc, mit Wert
    const auto ty = yForLevel (thresholdDb);
    g.setColour (pc);
    const float dashes[] = { 5.0f, 4.0f };
    g.drawDashedLine (Line<float> (b.getX(), ty, b.getRight(), ty), dashes, 2, 1.5f);
    // Beschriftung auf dunklem Grund, damit Kurven sie nicht durchkreuzen
    const auto label = "THRESHOLD " + ds::alu::withRealMinus (String (thresholdDb, 1)) + " dB";
    const auto labelFont = ds::alu::font (11.0f, ds::Weight::semiBold, true);
    const float tw = GlyphArrangement::getStringWidth (Font (labelFont), label);
    const auto box = Rectangle<float> (b.getRight() - 8.0f - tw - 8.0f, ty - 18.0f, tw + 8.0f, 15.0f);
    g.setColour (t.wellTop.withAlpha (0.85f));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (pc);
    g.setFont (labelFont);
    g.drawText (label, box, Justification::centred, false);
}

//==============================================================================
VocalCompressorEditor::VocalCompressorEditor (VocalCompressorProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    // Designschema Alu v2: gebürstete Platte, Plugin-Farbe nur auf dunklem Grund, Hell/Dunkel wie Windows
    lookAndFeel.setPluginColour (pluginColour());
    setLookAndFeel (&lookAndFeel);
    lookAndFeel.onThemeChanged = [this] { themeChanged(); };
    tooltips.setLookAndFeel (&lookAndFeel);

    // Auto-Makeup: flache LED-Taste im Kopf (7b)
    ds::alu::setFlatKey (autoMakeupButton);
    pb::setTextKey (autoMakeupButton, "label.automakeup");
    pb::setTooltipKey (autoMakeupButton, "tip.automakeup");
    autoMakeupButton.setWantsKeyboardFocus (true);
    autoMakeupButton.setMouseClickGrabsKeyboardFocus (false);
    autoMakeupAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (processor.params, "automakeup", autoMakeupButton);
    autoMakeupButton.onStateChange = [this] { updateReadouts (reductionReadout); };

    // Reglerzeile (7b): Bauteil je Parameter mit Tooltip (Wörterbuch Strings.cpp)
    using W = vocal::AluParamControl::Widget;
    const auto add = [this] (const char* id, W widget, const char* tip)
    {
        auto* c = controls.add (new vocal::AluParamControl (processor.params, id, widget));
        if (auto* s = c->getSlider())
        {
            pb::setTooltipKey (*s, tip);
            s->onValueChange = [this, c]
            {
                updateReadouts (reductionReadout);
                if (c->getWidget() == W::mini) c->repaint();
            };
        }
        else
            pb::setTooltipKey (*c, tip);
        addAndMakeVisible (c);
        return c;
    };
    row.push_back ({ { add ("threshold", W::knob, "tip.threshold") } });
    row.push_back ({ { add ("ratio", W::knob, "tip.ratio") } });
    row.push_back ({ { add ("attack", W::knob, "tip.attack") } });
    row.push_back ({ { add ("release", W::knob, "tip.release") } });
    row.push_back ({ { add ("knee", W::mini, "tip.knee") } });
    row.push_back ({ { add ("makeup", W::fader, "tip.makeup") } });
    row.push_back ({ { add ("schpf", W::knob, "tip.schpf") } });
    row.push_back ({ { add ("detect", W::switcher, "tip.detect") } });
    row.push_back ({ { add ("schpfon", W::key, "tip.schpfon") } });
    row.push_back ({ {}, true });
    row.push_back ({ { add ("mix", W::knob, "tip.mix") } });

    pb::setTooltipKey (meters, "tip.meters");
    for (auto* c : std::initializer_list<Component*> { &autoMakeupButton, &meters, &history, &presetBar })
        addAndMakeVisible (c);

    // Regler-Textboxen mit dem Alu-LookAndFeel neu anlegen (JUCE erzeugt sie beim setTextBoxStyle
    // noch mit dem Standard-LookAndFeel, bevor der Regler am Editor hängt)
    sendLookAndFeelChange();

    // Anfangsfokus beim Editor selbst, damit der Fokusring erst mit der Tab-Taste erscheint
    setWantsKeyboardFocus (true);
    themeChanged();

    setSize (940, 360);

    // Nur für Editor-Bilder ohne DAW: PB_DEMO_PRESET=N lädt Programm N (0 = Standard)
    if (const auto demoPreset = SystemStats::getEnvironmentVariable ("PB_DEMO_PRESET", {}); demoPreset.isNotEmpty())
        processor.setCurrentProgram (demoPreset.getIntValue());

    const auto s = processor.currentSettings();
    meters.setThresholdDb (s.thresholdDb);
    history.setThresholdDb (s.thresholdDb);
    updateReadouts (0.0f);

    // Nur für Editor-Bilder ohne DAW (VC_DEMO_HISTORY=1): Verlauf mit gesangsähnlichen Pegeln füllen
    if (SystemStats::getEnvironmentVariable ("VC_DEMO_HISTORY", {}).isNotEmpty())
    {
        Random rng (7);
        // Kennlinie aus den aktuellen Werten (auch mit PB_DEMO_PRESET)
        const float makeup = s.makeupDb + (s.autoMakeup ? Compressor::autoMakeupDb (s.thresholdDb, s.ratio, s.kneeDb) : 0.0f);
        float gr = 0.0f;
        for (int i = 0; i < 150; ++i)
        {
            const float phrase = std::sin ((float) i * 0.09f) > -0.3f ? 1.0f : 0.0f;          // Phrasen mit Pausen
            const float r = rng.nextFloat();
            const float level = phrase > 0.0f ? -20.0f + 6.0f * std::sin ((float) i * 0.7f) + 14.0f * r * r : -55.0f;
            const float target = Compressor::gainReductionDb (level, s.thresholdDb, s.ratio, s.kneeDb);
            gr = target > gr ? target : gr * 0.8f + target * 0.2f;
            history.push (level, level - gr + makeup, gr);
        }
        meters.push (MeterDisplay::in, -9.0f, 0.0);
        meters.push (MeterDisplay::gr, 4.6f, 0.0);
        meters.push (MeterDisplay::out, -9.5f, 0.0);
        updateReadouts (4.6f);
    }

    startTimerHz (30);
}

VocalCompressorEditor::~VocalCompressorEditor()
{
    stopTimer();
    controls.clear();
    tooltips.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void VocalCompressorEditor::languageChanged()
{
    // Beschriftungen, Tooltips und Auswahl neu; applyLanguage ruft resized() für alle (Mulden zeichnen ihren Grund neu)
    for (auto* c : controls)
        c->updateTexts();
    pb::applyLanguage (*this);
    resized();
    repaint();
}

void VocalCompressorEditor::themeChanged()
{
    meters.setLook (lookAndFeel.isDark(), lookAndFeel.getPluginColour());
    history.setLook (lookAndFeel.isDark(), lookAndFeel.getPluginColour());
    repaint();
}

void VocalCompressorEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounterHiRes() * 0.001;
    const auto dt = lastTime > 0.0 ? jlimit (0.0, 0.5, now - lastTime) : 1.0 / 30.0;
    lastTime = now;

    auto& comp = processor.getCompressor();
    const auto inDb  = Decibels::gainToDecibels (comp.getAndResetInputPeak(), -100.0f);
    const auto outDb = Decibels::gainToDecibels (comp.getAndResetOutputPeak(), -100.0f);
    const auto grDb  = comp.getAndResetGainReductionDb();

    const auto s = processor.currentSettings();
    meters.setThresholdDb (s.thresholdDb);
    meters.push (MeterDisplay::in, inDb, dt);
    meters.push (MeterDisplay::gr, grDb, dt);
    meters.push (MeterDisplay::out, outDb, dt);
    history.setThresholdDb (s.thresholdDb);
    history.push (inDb, outDb, grDb);

    updateReadouts (grDb);
}

void VocalCompressorEditor::updateReadouts (float grDb)
{
    reductionReadout = grDb > reductionReadout ? grDb : reductionReadout * 0.92f + grDb * 0.08f;
    const auto gr = reductionReadout < 0.05f ? String ("0.0 dB") : "-" + String (reductionReadout, 1) + " dB";

    // was insgesamt an Makeup draufkommt (Auto + Regler), aus den Einstellungen - stimmt auch ohne laufendes Audio
    const auto s = processor.currentSettings();
    float makeup = s.makeupDb + (s.autoMakeup ? Compressor::autoMakeupDb (s.thresholdDb, s.ratio, s.kneeDb) : 0.0f);
    makeup = jlimit (-Compressor::maxMakeupDb, Compressor::maxMakeupDb, makeup);
    const auto mk = String (makeup >= 0.0f ? "+" : "") + String (makeup, 1) + " dB";

    if (gr != reductionText || mk != makeupText)
    {
        reductionText = gr;
        makeupText = mk;
        repaint (getLocalBounds().removeFromTop (m::headerH));
    }
}

float VocalCompressorEditor::paintHeadExtras (Graphics* g) const
{
    // Kopf rechts (7b): [GR Mulde] [MAKEUP Mulde] [AUTO-MAKEUP], kein Bypass; Abstände 8 px
    const auto& t = lookAndFeel.theme();
    const float right = (float) autoMakeupButton.getX() + (float) ds::AluLookAndFeel::insetSide - (float) m::headGap;
    const auto makeupCaption = pb::tr ("param.makeup");
    if (g != nullptr)
    {
        const float x = vocal::drawHeadReadout (*g, right, 64.0f, makeupCaption, makeupText, t);
        return vocal::drawHeadReadout (*g, x - (float) m::headGap, 64.0f, "GR", reductionText, t);
    }
    return right - vocal::headReadoutWidth (64.0f, makeupCaption) - (float) m::headGap - vocal::headReadoutWidth (64.0f, "GR");
}

void VocalCompressorEditor::paint (Graphics& g)
{
    vocal::paintHead (g, lookAndFeel, getLocalBounds(), "Vocal Compressor");
    paintHeadExtras (&g);
    for (auto& r : seams)
        ds::alu::drawVerticalSeam (g, r, lookAndFeel.theme());
}

void VocalCompressorEditor::resized()
{
    const int w = getWidth(), h = getHeight();

    // Kopf (§6.1, 7b): Auto-Makeup als flache LED-Taste am rechten Rand (an der Stelle des Bypass)
    const int keyW = ds::alu::flatKeyWidth (autoMakeupButton.getButtonText());
    autoMakeupButton.setBounds (ds::AluLookAndFeel::boundsForRaised (
        { w - m::margin - keyW, (m::headerH - m::flatKeyH) / 2, keyW, m::flatKeyH }));

    // Preset-Leiste mittig im freien Platz zwischen Name und Kopf-Extras, Feld nach Fensterbreite
    {
        const int left = m::margin + (int) m::tagW + m::headGap + (int) std::ceil (vocal::headTitleWidth ("Vocal Compressor")) + m::headGap;
        const int right = (int) paintHeadExtras (nullptr) - m::headGap;
        const int arrows = 2 * (m::presetArrowW + 4);
        const int field = jlimit (60, m::presetFieldW (w), right - left - arrows);
        const int barW = arrows + field;
        const int x = jmax (left, left + (right - left - barW) / 2);
        presetBar.setBounds (x - ds::AluLookAndFeel::insetSide, 0, barW + 2 * ds::AluLookAndFeel::insetSide, m::headerH);
    }

    // Reglerzeile 118 px, 16 px über dem unteren Rand; darüber die Anzeigen (Meter 130 px + Verlauf, 10 px Abstand)
    const int rowTop = h - m::margin - m::rowH;
    const int top = m::headerH + m::displayGapTop;
    auto displays = Rectangle<int> (m::margin, top, w - 2 * m::margin, rowTop - m::displayGapBottom - top);
    meters.setBounds (displays.removeFromLeft (130));
    displays.removeFromLeft (10);
    history.setBounds (displays);

    seams = vocal::layoutRow (row, m::margin, w - 2 * m::margin, rowTop);
    repaint();
}
