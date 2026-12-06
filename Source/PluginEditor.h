#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DesignSystem.h"
#include "AluLookAndFeel.h"
#include "AluParamControl.h"

//==============================================================================
/** Anzeige in einer dunklen Mulde (Designschema Alu §6.6). Grund, Raster und Glasreflex werden gecacht,
    pro Bild wird nur der Inhalt gezeichnet. Farben nur aus dem Alu-Theme oder der Plugin-Farbe pc. */
class WellDisplay : public juce::Component,
                    public juce::SettableTooltipClient
{
public:
    /** Vom Editor bei Theme-Wechsel aufgerufen. */
    void setLook (bool isDark, juce::Colour pluginColour);

    void paint (juce::Graphics&) override;
    void resized() override { background = {}; }

protected:
    const ds::AluTheme& theme() const { return ds::AluTheme::get (dark); }

    /** Statischer Teil (Raster, Skala) - gecacht. */
    virtual void paintBackground (juce::Graphics&, juce::Rectangle<float> well, const ds::AluTheme&, juce::Colour pc) = 0;
    /** Bewegter Inhalt, auf die Mulde geclippt. */
    virtual void paintContent (juce::Graphics&, juce::Rectangle<float> well, const ds::AluTheme&, juce::Colour pc) = 0;

private:
    bool dark = false;
    juce::Colour lookColour = ds::AluTheme::aluIndigo();
    juce::Image background, overlay;
    float cachedScale = 0.0f;
};

//==============================================================================
/** Drei Pegelmeter in einer Mulde: Eingang (mit Threshold-Linie), Gain Reduction (von oben, in pc), Ausgang -
    jeweils mit Haltewert. */
class MeterDisplay : public WellDisplay
{
public:
    enum Index { in, gr, out };

    /** value: Pegel in dBFS bzw. Gain Reduction in dB (positiv). */
    void push (Index, float value, double dt);
    void setThresholdDb (float db);

    static constexpr float minDb = -48.0f, maxReductionDb = 24.0f;

protected:
    void paintBackground (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;
    void paintContent (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;

private:
    juce::Rectangle<float> barArea (int index) const;
    float levelProportion (int index, float value) const;

    struct Meter { float shown = 0.0f, hold = 0.0f; double holdAge = 0.0; };
    std::array<Meter, 3> meters { Meter { -100.0f, -100.0f }, Meter {}, Meter { -100.0f, -100.0f } };
    float thresholdDb = -18.0f;
};

//==============================================================================
/** Verlauf der letzten ~5 s auf einer dB-Skala: Eingang und Ausgang als Flächen von unten,
    Gain Reduction von oben, dazu die Threshold-Linie - so sieht man, was reinkommt und wie stark es geregelt wird. */
class LevelHistory : public WellDisplay
{
public:
    void push (float inputDb, float outputDb, float reductionDb);
    void setThresholdDb (float db);

    static constexpr float topDb = 6.0f, bottomDb = -42.0f;

protected:
    void paintBackground (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;
    void paintContent (juce::Graphics&, juce::Rectangle<float>, const ds::AluTheme&, juce::Colour) override;

private:
    juce::Rectangle<float> plotArea() const;
    float yForLevel (float db) const;
    float yForReduction (float db) const;

    static constexpr int length = 150;
    std::array<float, length> input {}, output {}, reduction {};
    int writePos = 0;
    float thresholdDb = -18.0f;
};

//==============================================================================
class VocalCompressorEditor : public juce::AudioProcessorEditor,
                              private juce::Timer,
                              private pb::i18n::Listener
{
public:
    explicit VocalCompressorEditor (VocalCompressorProcessor&);
    ~VocalCompressorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Plugin-Farbe pc (Designschema Alu §4): Violett, Kontrast >= 4,5 : 1 auf #121417. */
    static juce::Colour pluginColour() { return juce::Colour (0xFFB36BFF); }

private:
    void timerCallback() override;
    void updateReadouts (float grDb);
    void themeChanged();
    void languageChanged() override;

    /** Kopf rechts (7b): GR- und Makeup-Anzeige, flache Taste Auto-Makeup; kein Bypass. Ohne Graphics nur messen:
        gibt den linken Rand der Extras zurück. */
    float paintHeadExtras (juce::Graphics*) const;

    VocalCompressorProcessor& processor;
    ds::AluLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltips { this, 500 };
    pb::PresetBar presetBar { processor.presets() };

    // Die Sprache wählt der Nutzer in Faderhaus (%APPDATA%\Faderhaus\settings.json) - kein Sprachknopf im Kopf
    juce::ToggleButton autoMakeupButton;   // flache LED-Taste im Kopf (7b)
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoMakeupAttachment;

    MeterDisplay meters;
    LevelHistory history;

    // Reglerzeile (7b): Threshold, Ratio, Attack, Release, ~Knee, Makeup (Fader), SC HPF, Erkennung (Wahlschalter),
    // SC-Filter (Taster), Naht, Mix
    juce::OwnedArray<vocal::AluParamControl> controls;
    std::vector<vocal::RowItem> row;
    std::vector<juce::Rectangle<float>> seams;

    juce::String makeupText, reductionText;
    double lastTime = 0.0;
    float reductionReadout = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalCompressorEditor)
};
