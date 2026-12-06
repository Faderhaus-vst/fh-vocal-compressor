// Messprogramm für den DSP-Kern von Vocal Compressor.
// Exit-Code 0 = alle Prüfungen bestanden (läuft auch im Release-Workflow).

#include <juce_audio_basics/juce_audio_basics.h>
#include "../Source/Compressor.h"
#include "LegacyCompressor.h"

#include <cstdio>

using namespace juce;

namespace
{
    using Signal = std::array<std::vector<float>, 2>;

    Signal makeSignal (size_t length)
    {
        Signal s;
        for (auto& c : s) c.assign (length, 0.0f);
        return s;
    }

    /** In ungleichmäßigen Blöcken verarbeiten; optional vor jedem Block die Einstellungen ändern. */
    void processInBlocks (Compressor& comp, Signal& s, const Compressor::Settings& settings, int numChannels = 2,
                          std::function<Compressor::Settings (size_t)> settingsAt = {})
    {
        const int sizes[] = { 437, 128, 512, 61, 1024, 300, 1 };
        size_t pos = 0;
        for (int i = 0; pos < s[0].size(); ++i)
        {
            const auto n = jmin ((size_t) sizes[i % 7], s[0].size() - pos);
            float* ch[2] = { s[0].data() + pos, s[1].data() + pos };
            comp.process (ch, numChannels, (int) n, settingsAt ? settingsAt (pos) : settings);
            pos += n;
        }
    }

    float peakDb (const std::vector<float>& c, size_t from, size_t to)
    {
        float m = 0.0f;
        for (size_t i = from; i < to; ++i)
            m = jmax (m, std::abs (c[i]));
        return Decibels::gainToDecibels (m, -200.0f);
    }

    bool allOk = true;

    void check (bool ok, const String& what)
    {
        std::printf ("  [%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
        allOk = allOk && ok;
    }

    Compressor::Settings plain (float thresholdDb, float ratio, float kneeDb, float attackMs = 5.0f, float releaseMs = 50.0f)
    {
        Compressor::Settings s;
        s.thresholdDb = thresholdDb;
        s.ratio = ratio;
        s.kneeDb = kneeDb;
        s.attackMs = attackMs;
        s.releaseMs = releaseMs;
        s.autoMakeup = false;
        s.makeupDb = 0.0f;
        s.mix = 1.0f;
        return s;
    }

    /** Sinus (220 Hz, Gesangs-Lage) mit Spitze levelDb durch den Kompressor; gibt Ein- und Ausgangsspitze am Ende zurück. */
    std::pair<float, float> steadySine (double sr, float levelDb, const Compressor::Settings& settings)
    {
        Compressor comp;
        comp.prepare (sr);
        const auto len = (size_t) sr;
        auto s = makeSignal (len);
        const float amp = Decibels::decibelsToGain (levelDb);
        for (size_t i = 0; i < len; ++i)
            s[0][i] = s[1][i] = amp * (float) std::sin (MathConstants<double>::twoPi * 220.0 * (double) i / sr);
        const auto in = s[0];
        processInBlocks (comp, s, settings);
        const auto from = len - len / 4;
        return { peakDb (in, from, len), peakDb (s[0], from, len) };
    }
}

int main()
{
    for (const double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n=== %.0f Hz ===\n", sr);

        // ---------- 1. Statische Kennlinie und Ratio ----------
        {
            struct Curve { float t, r, k; };
            for (const auto c : { Curve { -24.0f, 2.0f, 0.0f }, Curve { -18.0f, 3.0f, 6.0f },
                                  Curve { -24.0f, 4.0f, 6.0f }, Curve { -30.0f, 10.0f, 12.0f } })
            {
                const auto settings = plain (c.t, c.r, c.k);
                float worst = 0.0f;
                for (float level = -48.0f; level <= 0.01f; level += 3.0f)
                {
                    const auto [inDb, outDb] = steadySine (sr, level, settings);
                    const float expected = Compressor::gainReductionDb (inDb, c.t, c.r, c.k);
                    worst = jmax (worst, std::abs ((inDb - outDb) - expected));
                }

                // Steigung oberhalb des Knies: 12 dB mehr Eingang -> 12/R dB mehr Ausgang
                const float l1 = c.t + 0.5f * c.k + 3.0f, l2 = l1 + 12.0f;
                const auto a = steadySine (sr, l1, settings);
                const auto b = steadySine (sr, l2, settings);
                const float slope = (b.second - a.second) / (b.first - a.first);

                std::printf ("Threshold %.0f dB, Ratio %.0f:1, Knee %.0f dB: max. Abweichung %.3f dB, Steigung %.4f (soll %.4f)\n",
                             c.t, c.r, c.k, worst, slope, 1.0f / c.r);
                check (worst < 0.1f, "Kennlinie stimmt auf 0,1 dB (Sinus -48 ... 0 dBFS)");
                check (std::abs (slope - 1.0f / c.r) < 0.01f, "Ratio stimmt (Steigung 1/R)");
            }
        }

        // ---------- 2. Unter dem Knie und bei Mix 0 %: bitgenau unverändert ----------
        {
            Random rng (11);
            const auto len = (size_t) (sr * 2.0);
            auto s = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
                for (auto& c : s)
                    c[i] = (rng.nextFloat() * 2.0f - 1.0f) * Decibels::decibelsToGain (-22.0f);   // Knie beginnt bei -21 dB
            const auto original = s;
            Compressor comp;
            comp.prepare (sr);
            processInBlocks (comp, s, plain (-18.0f, 3.0f, 6.0f));
            check (s == original, "Rauschen bis -22 dBFS (Threshold -18, Knee 6): bitgenau unveraendert");

            for (auto& c : s)
                for (auto& x : c) x *= 30.0f;   // weit über dem Threshold
            const auto loud = s;
            Compressor dry;
            dry.prepare (sr);
            auto settings = plain (-40.0f, 10.0f, 0.0f);
            settings.mix = 0.0f;
            processInBlocks (dry, s, settings);
            check (s == loud, "Mix 0 %: bitgenau das trockene Signal");
        }

        // ---------- 3. Attack- und Release-Zeiten (Gleichspannungs-Sprung, Verstärkung je Sample ablesbar) ----------
        {
            const int window = (int) std::lround (Compressor::detectorWindowMs * 0.001 * sr);
            for (const auto [attackMs, releaseMs] : { std::pair<float, float> { 1.0f, 50.0f },
                                                     std::pair<float, float> { 10.0f, 120.0f },
                                                     std::pair<float, float> { 50.0f, 500.0f } })
            {
                // Ausklang: ~15 Zeitkonstanten, bis die Gain Reduction von 22,5 dB exakt auf 0 ist
                const auto quiet = (size_t) (sr * 0.2), loud = (size_t) (sr * 1.0),
                           tail = (size_t) (sr * (1.0 + 16.0 * releaseMs * 0.001));
                auto s = makeSignal (quiet + loud + tail);
                for (size_t i = 0; i < s[0].size(); ++i)
                    s[0][i] = s[1][i] = (i >= quiet && i < quiet + loud) ? 1.0f : 0.001f;
                const auto in = s[0];

                Compressor comp;
                comp.prepare (sr);
                const auto settings = plain (-30.0f, 4.0f, 0.0f, attackMs, releaseMs);
                processInBlocks (comp, s, settings);

                const float full = Compressor::gainReductionDb (0.0f, -30.0f, 4.0f, 0.0f);   // 22,5 dB
                const auto grAt = [&] (size_t i) { return -20.0f * std::log10 (s[0][i] / in[i]); };

                size_t attackDone = quiet;
                while (attackDone < quiet + loud && grAt (attackDone) < full * (1.0f - std::exp (-1.0f)))
                    ++attackDone;
                const auto releaseStart = quiet + loud;
                size_t releaseDone = releaseStart;
                while (releaseDone < s[0].size() && grAt (releaseDone) > full * std::exp (-1.0f))
                    ++releaseDone;

                const double attackMeasured = (double) (attackDone - quiet) * 1000.0 / sr;
                const double releaseMeasured = (double) (releaseDone - releaseStart - (size_t) window) * 1000.0 / sr;
                std::printf ("Attack %.0f ms -> gemessen %.2f ms, Release %.0f ms -> gemessen %.2f ms (+ %.0f ms Detektor-Fenster), "
                             "GR am Ende des lauten Teils %.2f dB (soll %.2f)\n",
                             attackMs, attackMeasured, releaseMs, releaseMeasured, Compressor::detectorWindowMs,
                             grAt (releaseStart - 1), full);

                const double tolerance = 2000.0 / sr;   // 2 Samples
                check (std::abs (attackMeasured - attackMs) <= tolerance + attackMs * 0.01, "Attack-Zeit stimmt (63 % des Weges)");
                check (std::abs (releaseMeasured - releaseMs) <= tolerance + releaseMs * 0.01, "Release-Zeit stimmt (63 % zurueck)");
                check (std::abs (grAt (releaseStart - 1) - full) < 0.01f, "dauerhaft laut: volle Gain Reduction laut Kennlinie");

                bool exactAtEnd = true;
                for (auto i = s[0].size() - (size_t) (sr * 0.5); i < s[0].size(); ++i)
                    exactAtEnd = exactAtEnd && s[0][i] == in[i];
                check (exactAtEnd, "nach dem Release wieder bitgenau unveraendert");
            }
        }

        // ---------- 4. Keine Sprünge beim Drehen an den Reglern ----------
        {
            const auto len = (size_t) (sr * 4.0);
            auto s = makeSignal (len);
            for (auto& c : s) std::fill (c.begin(), c.end(), 0.5f);
            Random rng (5);
            std::vector<Compressor::Settings> states;
            for (int i = 0; i < 16; ++i)
            {
                Compressor::Settings st;
                st.thresholdDb = rng.nextBool() ? -60.0f : 0.0f;
                st.ratio = rng.nextBool() ? 1.0f : 20.0f;
                st.kneeDb = rng.nextBool() ? 0.0f : 24.0f;
                st.makeupDb = rng.nextBool() ? -12.0f : 24.0f;
                st.autoMakeup = rng.nextBool();
                st.mix = rng.nextBool() ? 0.0f : 1.0f;
                st.attackMs = 10.0f;
                st.releaseMs = 120.0f;
                states.push_back (st);
            }
            const auto every = (size_t) (sr * 0.25);
            Compressor comp;
            comp.prepare (sr);
            processInBlocks (comp, s, {}, 2, [&] (size_t pos) { return states[jmin (states.size() - 1, pos / every)]; });

            float worstStepDb = 0.0f;
            for (size_t i = 1; i < len; ++i)
                worstStepDb = jmax (worstStepDb, std::abs (20.0f * std::log10 (s[0][i] / s[0][i - 1])));
            std::printf ("Regler springen 16-mal zwischen den Extremen: groesste Aenderung %.4f dB pro Sample\n", worstStepDb);
            check (worstStepDb < 0.1f, "keine Spruenge in der Verstaerkung (< 0,1 dB pro Sample)");
        }

        // ---------- 5. Kanäle gekoppelt, Mono ----------
        {
            auto s = makeSignal ((size_t) (sr * 0.5));
            std::fill (s[0].begin(), s[0].end(), 1.0f);
            std::fill (s[1].begin(), s[1].end(), 0.05f);
            Compressor comp;
            comp.prepare (sr);
            processInBlocks (comp, s, plain (-30.0f, 4.0f, 6.0f));
            bool same = true;
            for (size_t i = 0; i < s[0].size(); ++i)
                same = same && std::abs (s[0][i] / 1.0f - s[1][i] / 0.05f) < 1.0e-5f;
            check (same, "beide Kanaele bekommen dieselbe Verstaerkung (lauter Kanal regelt, Stereobild bleibt)");

            auto m = makeSignal ((size_t) (sr * 0.5));
            std::fill (m[0].begin(), m[0].end(), 1.0f);
            Compressor mono;
            mono.prepare (sr);
            processInBlocks (mono, m, plain (-30.0f, 4.0f, 6.0f), 1);
            check (std::abs (m[0].back() - s[0].back()) < 1.0e-6f, "Mono regelt genauso wie Stereo");
        }

        // ---------- 6. Auto-Makeup ----------
        {
            struct Curve { float t, r, k; };
            for (const auto c : { Curve { -18.0f, 3.0f, 6.0f }, Curve { -30.0f, 8.0f, 6.0f }, Curve { -12.0f, 2.0f, 12.0f } })
            {
                auto settings = plain (c.t, c.r, c.k);
                settings.autoMakeup = true;
                const auto [inDb, outDb] = steadySine (sr, Compressor::autoMakeupReferenceDb, settings);
                std::printf ("Auto-Makeup (Threshold %.0f, %.0f:1): +%.2f dB, Spitze -10 dBFS rein -> %.2f dBFS raus\n",
                             c.t, c.r, Compressor::autoMakeupDb (c.t, c.r, c.k), outDb);
                check (std::abs (outDb - inDb) < 0.1f, "Spitzen bei -10 dBFS kommen gleich laut raus");
            }
        }

        // ---------- 7. Sidechain-Hochpass: 40-Hz-Burst unter dem Gesang ----------
        {
            // Gesang (220 Hz + Obertöne, Spitze um -24 dBFS, unter dem Threshold), von 0,5 bis 1,0 s ein 40-Hz-Burst (-8 dBFS)
            const auto len = (size_t) (sr * 1.5);
            auto base = makeSignal (len);
            for (size_t i = 0; i < len; ++i)
            {
                const double t = (double) i / sr;
                double v = 0.0;
                for (int h = 1; h <= 6; ++h)
                    v += std::sin (MathConstants<double>::twoPi * 220.0 * h * t) / h;
                v *= Decibels::decibelsToGain (-24.0) / 1.6;
                if (t >= 0.5 && t < 1.0)
                    v += Decibels::decibelsToGain (-8.0) * std::sin (MathConstants<double>::twoPi * 40.0 * t);
                base[0][i] = base[1][i] = (float) v;
            }

            for (const int detection : { (int) Compressor::peak, (int) Compressor::smooth })
            {
                float maxGr[2] {};
                for (const bool filter : { false, true })
                {
                    auto settings = plain (-18.0f, 4.0f, 6.0f, 5.0f, 80.0f);
                    settings.scFilter = filter;
                    settings.scHpfHz = 100.0f;
                    settings.detection = detection;
                    Compressor comp;
                    comp.prepare (sr);
                    auto s = base;
                    float gr = 0.0f;
                    const int block = 256;
                    for (size_t pos = 0; pos < len; pos += (size_t) block)
                    {
                        const auto n = (int) jmin ((size_t) block, len - pos);
                        float* ch[2] = { s[0].data() + pos, s[1].data() + pos };
                        comp.process (ch, 2, n, settings);
                        gr = jmax (gr, comp.getEnvelopeDb());
                    }
                    maxGr[filter ? 1 : 0] = gr;
                }
                std::printf ("40-Hz-Burst (%s): Gain Reduction ohne Filter %.1f dB, mit SC HPF 100 Hz %.1f dB\n",
                             detection == Compressor::peak ? "Spitze" : "Glatt", maxGr[0], maxGr[1]);
                check (maxGr[0] > 3.0f && maxGr[1] < 0.25f * maxGr[0],
                       "SC HPF: der Bass-Burst loest deutlich weniger Gain Reduction aus (unter 25 %)");
            }
        }

        // ---------- 8. Filter aus: bitgenau wie bisher (Vergleich mit dem alten Kern) ----------
        {
            const auto len = (size_t) (sr * 1.0);
            auto base = makeSignal (len);
            Random rng (11);
            for (size_t i = 0; i < len; ++i)
            {
                const double t = (double) i / sr;
                const double env = 0.5 + 0.5 * std::sin (MathConstants<double>::twoPi * 3.0 * t);
                base[0][i] = (float) (env * (0.4 * std::sin (MathConstants<double>::twoPi * 180.0 * t)
                                             + 0.3 * std::sin (MathConstants<double>::twoPi * 45.0 * t))
                                      + 0.02 * (rng.nextFloat() * 2.0f - 1.0f));
                base[1][i] = 0.7f * base[0][i];
            }

            bool same = true;
            for (const auto c : { std::array<float, 4> { -18.0f, 3.0f, 6.0f, 10.0f }, std::array<float, 4> { -30.0f, 10.0f, 0.0f, 1.0f } })
            {
                for (const float hpf : { 20.0f, 300.0f })   // ohne Filter darf die Eckfrequenz keine Rolle spielen
                {
                    Compressor::Settings now;
                    now.thresholdDb = c[0]; now.ratio = c[1]; now.kneeDb = c[2]; now.attackMs = c[3];
                    now.releaseMs = 90.0f; now.makeupDb = 1.5f; now.autoMakeup = true; now.mix = 0.8f;
                    now.scFilter = false; now.scHpfHz = hpf; now.detection = Compressor::peak;

                    legacy::Compressor::Settings old;
                    old.thresholdDb = now.thresholdDb; old.ratio = now.ratio; old.kneeDb = now.kneeDb; old.attackMs = now.attackMs;
                    old.releaseMs = now.releaseMs; old.makeupDb = now.makeupDb; old.autoMakeup = now.autoMakeup; old.mix = now.mix;

                    Compressor a;
                    a.prepare (sr);
                    legacy::Compressor b;
                    b.prepare (sr);
                    auto x = base, y = base;
                    const int sizes[] = { 437, 128, 512, 61, 1024, 300, 1 };
                    size_t pos = 0;
                    for (int i = 0; pos < len; ++i)
                    {
                        const auto n = (int) jmin ((size_t) sizes[i % 7], len - pos);
                        float* cx[2] = { x[0].data() + pos, x[1].data() + pos };
                        float* cy[2] = { y[0].data() + pos, y[1].data() + pos };
                        a.process (cx, 2, n, now);
                        b.process (cy, 2, n, old);
                        pos += (size_t) n;
                    }
                    same = same && x[0] == y[0] && x[1] == y[1];
                }
            }
            check (same, "SC-Filter aus, Erkennung Spitze: Ausgang bitgenau wie vor der Neuerung");
        }

        // ---------- 9. Erkennung "Glatt" (RMS 10 ms) ----------
        {
            auto peakSettings = plain (-24.0f, 4.0f, 6.0f);
            auto smoothSettings = peakSettings;
            smoothSettings.detection = Compressor::smooth;
            float worst = 0.0f;
            for (const float level : { -30.0f, -18.0f, -6.0f })
            {
                const auto p = steadySine (sr, level, peakSettings);
                const auto g = steadySine (sr, level, smoothSettings);
                worst = jmax (worst, std::abs (p.second - g.second));
            }
            std::printf ("Glatt gegen Spitze bei Sinus 220 Hz: max. %.2f dB Unterschied\n", worst);
            check (worst < 0.3f, "Glatt: ein Sinus wird wie bei Spitze bewertet (RMS x Wurzel 2, < 0,3 dB)");
        }
    }

    std::printf ("\n%s\n", allOk ? "ALLE PRUEFUNGEN BESTANDEN" : "PRUEFUNGEN FEHLGESCHLAGEN");
    return allOk ? 0 : 1;
}
