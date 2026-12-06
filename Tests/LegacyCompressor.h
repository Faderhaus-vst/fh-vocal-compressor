// Der Kompressor-Kern wie vor dem Sidechain-Filter (Stand 2a2455a), nur fuer den Bitgenau-Vergleich im Test.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
namespace legacy {


/**
    Kompressor für Gesang (Kanäle gekoppelt, bis 2 Kanäle, keine Latenz).

    Pro Sample:
      1. Pegel   = lauteste Kanal-Spitze, davon das Maximum der letzten 10 ms
                   (gleitendes Maximum: bei Tönen ab 50 Hz liegt das genau auf der Spitze und schwankt nicht
                   mit der Schwingung - sonst würde die Regelung im Takt der Welle "flattern" und verzerren)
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
    };

    static constexpr double detectorWindowMs = 10.0;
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

    juce::SmoothedValue<float> threshold, ratio, knee, makeup, mix;

    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }, maxReductionDb { 0.0f }, currentMakeupDb { 0.0f };
};



using namespace juce;

inline float Compressor::gainReductionDb (float inputDb, float thresholdDb, float ratio, float kneeDb) noexcept
{
    const float slope = 1.0f - 1.0f / jmax (1.0f, ratio);   // 0 bei 1:1, fast 1 bei 20:1
    const float over = inputDb - thresholdDb;
    const float halfKnee = 0.5f * jmax (0.0f, kneeDb);

    if (over <= -halfKnee)
        return 0.0f;

    if (over < halfKnee)
    {
        // weiches Knie: quadratischer Übergang, trifft Steigung und Wert an beiden Enden
        const float d = over + halfKnee;
        return slope * d * d / (4.0f * halfKnee);
    }

    return slope * over;
}

inline float Compressor::coefficientFor (double ms, double sr) noexcept
{
    const double samples = jmax (1.0e-3, ms) * 0.001 * sr;
    return (float) std::exp (-1.0 / samples);
}

inline void Compressor::prepare (double sr)
{
    sampleRate = sr;
    window = jmax (1, (int) std::lround (detectorWindowMs * 0.001 * sr));
    dequeValue.assign ((size_t) window + 1, 0.0f);
    dequeIndex.assign ((size_t) window + 1, 0);

    for (auto* v : { &threshold, &ratio, &knee, &makeup, &mix })
        v->reset (sr, 0.05);

    reset();
}

inline void Compressor::reset() noexcept
{
    dequeHead = dequeSize = 0;
    sampleIndex = 0;
    env = 0.0f;
    firstBlock = true;
}

inline void Compressor::process (float* const* channels, int numChannels, int numSamples, const Settings& s) noexcept
{
    if (numChannels <= 0 || numSamples <= 0 || dequeValue.empty())
        return;

    const float targetRatio = jmax (1.0f, s.ratio);
    const float targetKnee = jmax (0.0f, s.kneeDb);
    float targetMakeup = s.makeupDb + (s.autoMakeup ? autoMakeupDb (s.thresholdDb, targetRatio, targetKnee) : 0.0f);
    targetMakeup = jlimit (-maxMakeupDb, maxMakeupDb, targetMakeup);
    const float targetMix = jlimit (0.0f, 1.0f, s.mix);

    if (firstBlock)
    {
        threshold.setCurrentAndTargetValue (s.thresholdDb);
        ratio.setCurrentAndTargetValue (targetRatio);
        knee.setCurrentAndTargetValue (targetKnee);
        makeup.setCurrentAndTargetValue (targetMakeup);
        mix.setCurrentAndTargetValue (targetMix);
        firstBlock = false;
    }
    else
    {
        threshold.setTargetValue (s.thresholdDb);
        ratio.setTargetValue (targetRatio);
        knee.setTargetValue (targetKnee);
        makeup.setTargetValue (targetMakeup);
        mix.setTargetValue (targetMix);
    }

    const float attack = coefficientFor (s.attackMs, sampleRate);
    const float release = coefficientFor (s.releaseMs, sampleRate);
    const int cap = (int) dequeValue.size();

    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : nullptr;

    float inMax = 0.0f, outMax = 0.0f, grMax = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        const float peak = jmax (std::abs (l), std::abs (r));
        inMax = jmax (inMax, peak);

        // gleitendes Maximum der letzten 'window' Samples
        while (dequeSize > 0 && dequeValue[(size_t) ((dequeHead + dequeSize - 1) % cap)] <= peak)
            --dequeSize;
        const int pos = (dequeHead + dequeSize) % cap;
        dequeValue[(size_t) pos] = peak;
        dequeIndex[(size_t) pos] = sampleIndex;
        ++dequeSize;
        while (dequeIndex[(size_t) dequeHead] <= sampleIndex - window)
        {
            dequeHead = (dequeHead + 1) % cap;
            --dequeSize;
        }
        ++sampleIndex;
        const float level = dequeValue[(size_t) dequeHead];

        const float t = threshold.getNextValue();
        const float ra = ratio.getNextValue();
        const float k = knee.getNextValue();
        const float mk = makeup.getNextValue();
        const float m = mix.getNextValue();

        const float target = level > 1.0e-9f ? gainReductionDb (20.0f * std::log10 (level), t, ra, k) : 0.0f;
        const float c = target > env ? attack : release;
        env = target + c * (env - target);
        if (env < 1.0e-5f)
            env = 0.0f;   // sauber auf 0 statt ewig gegen 0 laufen (bitgenau unter der Schwelle, keine Denormals)
        grMax = jmax (grMax, env);

        const float gainDb = mk - env;
        const float g = gainDb == 0.0f ? 1.0f : std::pow (10.0f, gainDb * 0.05f);

        const auto apply = [g, m] (float x)
        {
            const float wet = x * g;
            if (m >= 1.0f) return wet;
            if (m <= 0.0f) return x;
            return x + m * (wet - x);
        };

        const float yl = apply (l);
        left[i] = yl;
        float yr = 0.0f;
        if (right != nullptr)
            right[i] = yr = apply (r);
        outMax = jmax (outMax, jmax (std::abs (yl), std::abs (yr)));
    }

    if (inMax > inputPeak.load())          inputPeak.store (inMax);
    if (outMax > outputPeak.load())        outputPeak.store (outMax);
    if (grMax > maxReductionDb.load())     maxReductionDb.store (grMax);
    currentMakeupDb.store (makeup.getCurrentValue());
}
}
