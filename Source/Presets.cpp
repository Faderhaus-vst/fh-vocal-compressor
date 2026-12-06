#include "PluginProcessor.h"

// Werks-Presets (Aufbau wie FH Kit / FH Microwave): Kategorie nach Einsatz, je Kategorie von zurückhaltend
// über die Arbeitseinstellung bis extrem. Nur Abweichungen vom Standard (Threshold −18 dB, Ratio 3:1,
// Attack 10 ms, Release 120 ms, Knee 6 dB, Makeup 0 dB, Auto-Makeup an, Mix 100 %,
// SC HPF 100 Hz an, Erkennung 0 = Spitze / 1 = Glatt), Werte in Anzeige-Einheiten.
std::vector<pb::Preset> VocalCompressorProcessor::getFactoryPresets()
{
    return {
        { "Gesang", "Leicht glätten",        { { "threshold", -14 }, { "ratio", 2 },    { "attack", 15 },   { "release", 150 }, { "knee", 10 }, { "detect", 1 } } },
        { "Gesang", "Gesang allround",            { { "attack", 6 },      { "release", 100 } } },
        { "Gesang", "Stimme nach vorne",          { { "threshold", -22 }, { "ratio", 4 },    { "attack", 3 },    { "release", 70 },  { "knee", 4 } } },
        { "Gesang", "Fest im Griff",              { { "threshold", -28 }, { "ratio", 6 },    { "attack", 1.5f }, { "release", 50 },  { "knee", 2 } } },

        { "Rap", "Rap präsent",              { { "threshold", -20 }, { "ratio", 4 },    { "attack", 4 },    { "release", 60 },  { "knee", 4 } } },
        { "Rap", "Rap mit Biss",                  { { "threshold", -26 }, { "ratio", 8 },    { "attack", 8 },    { "release", 40 },  { "knee", 2 } } },

        { "Sprache", "Sprache ausgleichen", { { "threshold", -20 }, { "ratio", 2.5f }, { "release", 200 }, { "knee", 12 }, { "detect", 1 } } },
        { "Sprache", "Radiostimme",     { { "threshold", -30 }, { "ratio", 5 },    { "attack", 2 },    { "knee", 6 } } },

        { "Chor", "Backings kleben", { { "threshold", -24 }, { "attack", 20 }, { "release", 200 }, { "knee", 12 }, { "detect", 1 } } },
        { "Chor", "Chor flach",         { { "threshold", -32 }, { "ratio", 6 },    { "attack", 5 },    { "release", 150 }, { "knee", 8 } } },

        { "Parallel", "Parallele Dichte",    { { "threshold", -36 }, { "ratio", 10 },   { "attack", 1 },    { "release", 80 },  { "knee", 0 }, { "mix", 40 } } },

        { "Kreativ", "Platt gedrückt",       { { "threshold", -45 }, { "ratio", 20 },   { "attack", 0.1f }, { "release", 300 }, { "knee", 0 } } },
    };
}
