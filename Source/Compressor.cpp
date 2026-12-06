#include "Compressor.h"

using namespace juce;

float Compressor::gainReductionDb (float inputDb, float thresholdDb, float ratio, float kneeDb) noexcept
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

float Compressor::coefficientFor (double ms, double sr) noexcept
{
    const double samples = jmax (1.0e-3, ms) * 0.001 * sr;
    return (float) std::exp (-1.0 / samples);
}

void Compressor::prepare (double sr)
{
    sampleRate = sr;
    window = jmax (1, (int) std::lround (detectorWindowMs * 0.001 * sr));
    dequeValue.assign ((size_t) window + 1, 0.0f);
    dequeIndex.assign ((size_t) window + 1, 0);
    rmsRing.assign ((size_t) window, 0.0f);

    for (auto* v : { &threshold, &ratio, &knee, &makeup, &mix })
        v->reset (sr, 0.05);

    reset();
}

void Compressor::reset() noexcept
{
    dequeHead = dequeSize = 0;
    sampleIndex = 0;
    env = 0.0f;
    firstBlock = true;
    for (auto& ch : svf) ch[0] = ch[1] = 0.0f;
    std::fill (rmsRing.begin(), rmsRing.end(), 0.0f);
    rmsPos = 0;
    rmsSum = 0.0;
}

void Compressor::process (float* const* channels, int numChannels, int numSamples, const Settings& s) noexcept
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

    // Sidechain-Hochpass 2. Ordnung (Butterworth, Q = 0,707) als TPT-SVF
    const float scG = (float) std::tan (MathConstants<double>::pi
                                        * jlimit ((double) minScHpfHz, (double) maxScHpfHz, (double) s.scHpfHz) / sampleRate);
    const float scK = MathConstants<float>::sqrt2;
    const float scH = 1.0f / (1.0f + scG * (scG + scK));
    const auto highpass = [scG, scK, scH] (float x, float* st) noexcept
    {
        const float hp = (x - (scK + scG) * st[0] - st[1]) * scH;
        const float bp = scG * hp + st[0];
        st[0] = scG * hp + bp;
        const float lp = scG * bp + st[1];
        st[1] = scG * bp + lp;
        return hp;
    };
    const bool smoothDetect = s.detection == smooth;
    const auto rmsScale = 2.0 / (double) window;   // mittlere Leistung * 2: Sinus liegt auf seiner Spitze

    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : nullptr;

    float inMax = 0.0f, outMax = 0.0f, grMax = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        const float peak = jmax (std::abs (l), std::abs (r));
        inMax = jmax (inMax, peak);

        // Erkennung: ohne Sidechain-Filter genau der bisherige Spitzenwert
        const float hl = highpass (l, svf[0]);
        const float hr = right != nullptr ? highpass (r, svf[1]) : hl;
        const float detect = s.scFilter ? jmax (std::abs (hl), std::abs (hr)) : peak;

        // RMS ("Glatt"): laufende Summe der Quadrate über das Fenster
        rmsSum += (double) (detect * detect) - (double) rmsRing[(size_t) rmsPos];
        rmsRing[(size_t) rmsPos] = detect * detect;
        if (++rmsPos >= window)
        {
            rmsPos = 0;
            rmsSum = 0.0;   // je Umlauf neu summieren, damit sich keine Rundungsfehler ansammeln
            for (auto v : rmsRing) rmsSum += (double) v;
        }

        // gleitendes Maximum der letzten 'window' Samples
        while (dequeSize > 0 && dequeValue[(size_t) ((dequeHead + dequeSize - 1) % cap)] <= detect)
            --dequeSize;
        const int pos = (dequeHead + dequeSize) % cap;
        dequeValue[(size_t) pos] = detect;
        dequeIndex[(size_t) pos] = sampleIndex;
        ++dequeSize;
        while (dequeIndex[(size_t) dequeHead] <= sampleIndex - window)
        {
            dequeHead = (dequeHead + 1) % cap;
            --dequeSize;
        }
        ++sampleIndex;
        const float level = smoothDetect ? (float) std::sqrt (jmax (0.0, rmsSum * rmsScale)) : dequeValue[(size_t) dequeHead];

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
