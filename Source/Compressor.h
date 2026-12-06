#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/**
    Kompressor für Gesang (Kanäle gekoppelt, bis 2 Kanäle, keine Latenz).

    Pro Sample:
      0. Erkennung: optional über einen Sidechain-Hochpass (nur für die Regelung, der Klang bleibt unberührt)
      1. Pegel   = lauteste Kanal-Spitze, davon das Maximum der letzten 10 ms
                   (gleitendes Maximum: bei Tönen ab 50 Hz liegt das genau auf der Spitze und schwankt nicht
                   mit der Schwingung - sonst würde die Regelung im Takt der Welle "flattern" und verzerren)
                   oder "Glatt": RMS über dieselben 10 ms (mal Wurzel 2, damit ein Sinus wie bei "Spitze" auf seiner Spitze liegt)
      2. Soll-GR = statische Kennlinie mit weichem Knie (Threshold, Ratio, Knee), in dB
      3. GR      = Soll-GR geglättet: steigt mit der Attack-, fällt mit der Release-Zeitkonstante
                   (63 % des Weges nach Attack bzw. Release; beim Loslassen kommen die 10 ms Fenster davor)
      4. Ausgang = Eingang * 10^((Makeup - GR) / 20), mit Mix gegen das trockene Signal überblendet

    Threshold, Ratio, Knee, Makeup und Mix werden über 50 ms geglättet - keine Klicks beim Drehen.
    Unter dem Knie, ohne Makeup und bei Mix 100 % ist der Ausgang bitgenau der Eingang.
    Audio-Thread: keine Allokation, keine Locks.
*/
class Compressor
{
public:
    enum Detection { peak = 0, smooth = 1 };

    struct Settings
    {
        float thresholdDb = -18.0f;
        float ratio = 3.0f;
        float attackMs = 10.0f;
        float releaseMs = 120.0f;
        float kneeDb = 6.0f;
        float makeupDb = 0.0f;     // von Hand, kommt zum Auto-Makeup dazu
        bool autoMakeup = true;
        float mix = 1.0f;          // 0 = trocken, 1 = voll komprimiert

        // Erkennung (wirkt nur auf die Regelung, nicht auf den Klang)
        bool scFilter = false;     // Sidechain-Hochpass an: Tiefen (Rumpeln, Plosive, Brummen) regeln nicht mit
        float scHpfHz = 100.0f;    // Eckfrequenz, 12 dB/Oktave (Butterworth)
        int detection = peak;      // peak = gleitendes Maximum 10 ms, smooth = RMS 10 ms
    };

    static constexpr double detectorWindowMs = 10.0;
    static constexpr float minScHpfHz = 20.0f, maxScHpfHz = 300.0f;
    static constexpr float autoMakeupReferenceDb = -10.0f;   // Spitzen auf diesem Pegel kommen mit Auto-Makeup gleich laut raus
    static constexpr float maxMakeupDb = 30.0f;

    /** Statische Kennlinie: Gain Reduction in dB (>= 0) für einen Pegel in dBFS. */
    static float gainReductionDb (float inputDb, float thresholdDb, float ratio, float kneeDb) noexcept;

    /** Makeup, das Auto-Makeup für diese Einstellung hinzufügt. */
    static float autoMakeupDb (float thresholdDb, float ratio, float kneeDb) noexcept
    {
        return gainReductionDb (autoMakeupReferenceDb, thresholdDb, ratio, kneeDb);
    }

    /** Allokiert. Nicht auf dem Audio-Thread aufrufen. */
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Verarbeitet an Ort und Stelle. numChannels 1 oder 2. */
    void process (float* const* channels, int numChannels, int numSamples, const Settings&) noexcept;

    /** Zeitkonstante in Samples -> Koeffizient eines Einpol-Filters. */
    static float coefficientFor (double ms, double sampleRate) noexcept;

    // Anzeige (seit dem letzten Abholen): Spitzen linear, Gain Reduction in dB (positiv)
    float getAndResetInputPeak() noexcept          { return inputPeak.exchange (0.0f); }
    float getAndResetOutputPeak() noexcept         { return outputPeak.exchange (0.0f); }
    float getAndResetGainReductionDb() noexcept    { return maxReductionDb.exchange (0.0f); }
    float getCurrentMakeupDb() const noexcept      { return currentMakeupDb.load(); }

    /** Aktuelle (geglättete) Gain Reduction in dB - für Tests. */
    float getEnvelopeDb() const noexcept           { return env; }

private:
    double sampleRate = 44100.0;
    bool firstBlock = true;

    // gleitendes Maximum über das Detektor-Fenster (monotone Warteschlange)
    int window = 1;
    std::vector<float> dequeValue;
    std::vector<juce::int64> dequeIndex;
    int dequeHead = 0, dequeSize = 0;
    juce::int64 sampleIndex = 0;

    float env = 0.0f;   // Gain Reduction in dB

    // Sidechain-Hochpass (TPT-SVF, je Kanal zwei Zustände) - läuft immer mit, damit Umschalten nicht springt
    float svf[2][2] {};

    // RMS über dasselbe 10-ms-Fenster: Ringpuffer der Quadrate, laufende Summe (wird je Umlauf neu summiert)
    std::vector<float> rmsRing;
    int rmsPos = 0;
    double rmsSum = 0.0;

    juce::SmoothedValue<float> threshold, ratio, knee, makeup, mix;

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, maxReductionDb { 0.0f }, currentMakeupDb { 0.0f };
};
