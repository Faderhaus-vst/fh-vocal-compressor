// FH Vocal Compressor: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen und -Kategorien: Schlüssel = bisheriger deutscher Name (steht so in Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Regler-Beschriftung)
        { "param.threshold",  "Threshold",     "Threshold" },
        { "param.ratio",      "Ratio",         "Ratio" },
        { "param.attack",     "Attack",        "Attack" },
        { "param.release",    "Release",       "Release" },
        { "param.knee",       "Knee",          "Knee" },
        { "param.makeup",     "Makeup",        "Makeup" },
        { "param.automakeup", "Auto Makeup",   "Auto Makeup" },
        { "param.mix",        "Mix",           "Mix" },
        { "param.schpf",      "SC HPF",        "SC HPF" },
        { "param.schpfon",    "SC Filter",     "SC-Filter" },
        { "param.detect",     "Detection",     "Erkennung" },
        { "choice.detect.peak",   "Peak",      "Spitze" },
        { "choice.detect.smooth", "Smooth",    "Glatt" },

        // Oberfläche
        { "label.automakeup",     "Auto Makeup",     "Auto-Makeup" },
        { "label.gainReduction",  "Gain Reduction",  "Gain Reduction" },
        { "label.output",         "Output",          "Ausgang" },
        { "label.input",          "Input",           "Eingang" },

        // Tooltips
        { "tip.automakeup", "Automatically makes up for the lost level: peaks at −10 dBFS come out just as loud. "
                            "The Makeup knob is added on top.",
                            "Gleicht den Lautstärkeverlust automatisch aus: Spitzen bei −10 dBFS kommen gleich laut "
                            "wieder raus. Der Makeup-Regler kommt noch dazu." },
        { "tip.threshold",  "Above this level the signal is turned down. Lower = more compression (dashed line).",
                            "Ab diesem Pegel wird leiser geregelt. Tiefer = mehr Kompression (gestrichelte Linie)." },
        { "tip.ratio",      "How hard: at 3:1, 3 dB above the threshold become just 1 dB. Vocals usually 2:1 to 4:1.",
                            "Wie stark: bei 3:1 wird aus 3 dB über dem Threshold nur noch 1 dB. Gesang meist 2:1 bis 4:1." },
        { "tip.attack",     "How fast it grabs. Longer lets consonants through (more bite), shorter catches them.",
                            "Wie schnell er zupackt. Länger lässt Konsonanten durch (mehr Biss), kürzer fängt sie ab." },
        { "tip.release",    "How fast it lets go. Short = livelier, long = more even, but more prone to pumping.",
                            "Wie schnell er wieder loslässt. Kurz = lebendiger, lang = gleichmäßiger, aber eher Pumpen." },
        { "tip.knee",       "Soft transition around the threshold: large = less noticeable onset, 0 = hard.",
                            "Weicher Übergang rund um den Threshold: groß = unauffälliger Einsatz, 0 = hart." },
        { "tip.makeup",     "Turns the signal back up after compression (on top of Auto Makeup).",
                            "Macht nach der Kompression wieder lauter (zusätzlich zum Auto-Makeup)." },
        { "tip.mix",        "Blend with the unprocessed signal (parallel compression). 100 % = compressed only.",
                            "Mischung mit dem unbearbeiteten Signal (Parallel-Kompression). 100 % = nur komprimiert." },
        { "tip.schpf",      "Sidechain high-pass: lows below this frequency (rumble, plosives, hum) don't trigger compression. "
                            "Affects the detection only, the sound stays the same.",
                            "Sidechain-Hochpass: Tiefen unter dieser Frequenz (Rumpeln, Plosive, Brummen) lösen keine Kompression aus. "
                            "Wirkt nur auf die Erkennung, der Klang bleibt." },
        { "tip.detect",     "Peak: reacts to every peak (fast, controlled). Smooth: average level over 10 ms (RMS) – calmer, more natural.",
                            "Spitze: reagiert auf jede Spitze (schnell, kontrolliert). Glatt: mittlerer Pegel über 10 ms (RMS) – ruhiger, natürlicher." },
        { "tip.schpfon",    "Sidechain high-pass on/off. Off = detection on the full signal, as before.",
                            "Sidechain-Hochpass an/aus. Aus = Erkennung wie früher über das volle Signal." },
        { "tip.meters",     "Level: input (with threshold line), gain reduction, output.",
                            "Pegel: Eingang (mit Threshold-Linie), Gain Reduction, Ausgang." },

        // Preset-Kategorien (Gesang, Sprache, Kreativ kommen aus dem Kit)
        { "Rap",                 "Rap",                   "Rap" },
        { "Chor",                "Choir",                 "Chor" },
        { "Parallel",            "Parallel",              "Parallel" },

        // Werks-Presets
        { "Leicht glätten",      "Gentle Smoothing",      "Leicht glätten" },
        { "Gesang allround",     "Vocal All-Rounder",     "Gesang allround" },
        { "Stimme nach vorne",   "Vocal Upfront",         "Stimme nach vorne" },
        { "Fest im Griff",       "Firm Grip",             "Fest im Griff" },
        { "Rap präsent",         "Rap Presence",          "Rap präsent" },
        { "Rap mit Biss",        "Rap with Bite",         "Rap mit Biss" },
        { "Sprache ausgleichen", "Even Out Speech",       "Sprache ausgleichen" },
        { "Radiostimme",         "Radio Voice",           "Radiostimme" },
        { "Backings kleben",     "Glued Backings",        "Backings kleben" },
        { "Chor flach",          "Flat Choir",            "Chor flach" },
        { "Parallele Dichte",    "Parallel Density",      "Parallele Dichte" },
        { "Platt gedrückt",      "Squashed Flat",         "Platt gedrückt" },
    };
    return table;
}
