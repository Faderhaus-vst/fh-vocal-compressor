#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PbFrame.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout VocalCompressorProcessor::createParameters()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    const auto ms = [] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; };

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "threshold", 1 }, "param.threshold", NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -18.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    NormalisableRange<float> ratioRange (1.0f, 20.0f, 0.1f);
    ratioRange.setSkewForCentre (4.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "ratio", 1 }, "param.ratio", ratioRange, 3.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + ":1"; })));

    NormalisableRange<float> attackRange (0.1f, 100.0f, 0.1f);
    attackRange.setSkewForCentre (10.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "attack", 1 }, "param.attack", attackRange, 10.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (ms)));

    NormalisableRange<float> releaseRange (10.0f, 1000.0f, 1.0f);
    releaseRange.setSkewForCentre (120.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "release", 1 }, "param.release", releaseRange, 120.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction (ms)));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "knee", 1 }, "param.knee", NormalisableRange<float> (0.0f, 24.0f, 0.5f), 6.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (db)));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "makeup", 1 }, "param.makeup", NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")
                                       .withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; })));

    layout.add (std::make_unique<pb::Translated<AudioParameterBool>> (ParameterID { "automakeup", 1 }, "param.automakeup", true, pb::translatedOnOff()));

    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "mix", 1 }, "param.mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%")
                                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));

    // Erkennung: nur für die Regelung, der Klang bleibt unberührt
    NormalisableRange<float> scRange (Compressor::minScHpfHz, Compressor::maxScHpfHz, 1.0f);
    scRange.setSkewForCentre (100.0f);
    layout.add (std::make_unique<pb::Translated<AudioParameterFloat>> (
        ParameterID { "schpf", 1 }, "param.schpf", scRange, 100.0f,
        AudioParameterFloatAttributes().withLabel ("Hz")
                                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    layout.add (std::make_unique<pb::Translated<AudioParameterBool>> (ParameterID { "schpfon", 1 }, "param.schpfon", true, pb::translatedOnOff()));
    // Auswahl-Einträge sind Schlüssel, gespeichert wird der Index (Reihenfolge nie ändern)
    const StringArray detectChoices { "choice.detect.peak", "choice.detect.smooth" };
    layout.add (std::make_unique<pb::Translated<AudioParameterChoice>> (ParameterID { "detect", 1 }, "param.detect", detectChoices, 0,
                                                                         pb::translatedChoices (detectChoices)));

    return layout;
}

VocalCompressorProcessor::VocalCompressorProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "VocalCompressor", createParameters()),
      hostLanguage (*this)
{
    thresholdParam  = params.getRawParameterValue ("threshold");
    ratioParam      = params.getRawParameterValue ("ratio");
    attackParam     = params.getRawParameterValue ("attack");
    releaseParam    = params.getRawParameterValue ("release");
    kneeParam       = params.getRawParameterValue ("knee");
    makeupParam     = params.getRawParameterValue ("makeup");
    autoMakeupParam = params.getRawParameterValue ("automakeup");
    mixParam        = params.getRawParameterValue ("mix");
    scHpfParam      = params.getRawParameterValue ("schpf");
    scHpfOnParam    = params.getRawParameterValue ("schpfon");
    detectParam     = params.getRawParameterValue ("detect");
}

bool VocalCompressorProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto in = layout.getMainInputChannelSet();
    const auto out = layout.getMainOutputChannelSet();
    return in == out && (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo());
}

void VocalCompressorProcessor::prepareToPlay (double sampleRate, int)
{
    compressor.prepare (sampleRate);
}

Compressor::Settings VocalCompressorProcessor::currentSettings() const noexcept
{
    Compressor::Settings s;
    s.thresholdDb = thresholdParam->load();
    s.ratio       = ratioParam->load();
    s.attackMs    = attackParam->load();
    s.releaseMs   = releaseParam->load();
    s.kneeDb      = kneeParam->load();
    s.makeupDb    = makeupParam->load();
    s.autoMakeup  = autoMakeupParam->load() > 0.5f;
    s.mix         = mixParam->load() * 0.01f;
    s.scFilter    = scHpfOnParam->load() > 0.5f;
    s.scHpfHz     = scHpfParam->load();
    s.detection   = roundToInt (detectParam->load()) == 1 ? Compressor::smooth : Compressor::peak;
    return s;
}

void VocalCompressorProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    compressor.process (buffer.getArrayOfWritePointers(), jmin (2, buffer.getNumChannels()), buffer.getNumSamples(),
                        currentSettings());
}

void VocalCompressorProcessor::getStateInformation (MemoryBlock& destData)
{
    if (presetManager != nullptr)
        presetManager->writeModifiedFlag();   // "*" nach dem Neuladen erhalten
    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VocalCompressorProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (params.state.getType()))
    {
        params.replaceState (ValueTree::fromXml (*xml));
        presets().stateRestored();
    }
}

//--- Presets / Programme (wie kit/PbPlugin.cpp) ----------------------------------
pb::PresetManager& VocalCompressorProcessor::presets()
{
    if (presetManager == nullptr)
        presetManager = std::make_unique<pb::PresetManager> (params, getFactoryPresets(), String (JucePlugin_Name));
    return *presetManager;
}

int VocalCompressorProcessor::getNumPrograms()
{
    return 1 + (int) presets().getFactoryPresets().size();
}

int VocalCompressorProcessor::getCurrentProgram()
{
    auto& p = presets();
    if (p.currentIsUser())
        return 0;
    const auto& list = p.getFactoryPresets();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name == p.getCurrentName() && list[i].category == p.getCurrentCategory())
            return (int) i + 1;
    return 0;
}

void VocalCompressorProcessor::setCurrentProgram (int index)
{
    // Gleiches Programm nicht neu laden: manche Hosts melden das Programm nach dem Laden eines Projekts
    // noch einmal - das würde verstellte Werte auf das Preset zurücksetzen.
    if (index == getCurrentProgram() && ! presets().currentIsUser())
        return;
    if (index <= 0) presets().loadDefault();
    else            presets().loadFactory (index - 1);
}

const String VocalCompressorProcessor::getProgramName (int index)
{
    if (index <= 0)
        return pb::tr ("Standard");
    const auto& list = presets().getFactoryPresets();
    if (! isPositiveAndBelow (index - 1, (int) list.size()))
        return {};
    const auto& p = list[(size_t) index - 1];
    return pb::programName (p.category, p.name);
}

AudioProcessorEditor* VocalCompressorProcessor::createEditor()
{
    return new pb::frame::Framed<VocalCompressorEditor> (*this, pb::frame::Kind::gold);   // Goldrahmen (Vocal-Reihe)
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalCompressorProcessor();
}
