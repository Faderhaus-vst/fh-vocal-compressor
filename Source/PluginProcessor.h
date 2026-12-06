#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PbPresets.h"
#include "PbI18nParams.h"
#include "Compressor.h"

class VocalCompressorProcessor : public juce::AudioProcessor
{
public:
    VocalCompressorProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.0; }

    // Programme = Standard + Werks-Presets (für den Preset-Browser des Hosts), wie im FH Kit
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState params;

    /** Presets laden/speichern (Message-Thread). Werks-Presets in Presets.cpp. */
    pb::PresetManager& presets();
    static std::vector<pb::Preset> getFactoryPresets();

    Compressor& getCompressor() noexcept                { return compressor; }
    Compressor::Settings currentSettings() const noexcept;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();

    Compressor compressor;
    std::atomic<float>* thresholdParam = nullptr;
    std::atomic<float>* ratioParam = nullptr;
    std::atomic<float>* attackParam = nullptr;
    std::atomic<float>* releaseParam = nullptr;
    std::atomic<float>* kneeParam = nullptr;
    std::atomic<float>* makeupParam = nullptr;
    std::atomic<float>* autoMakeupParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* scHpfParam = nullptr;
    std::atomic<float>* scHpfOnParam = nullptr;
    std::atomic<float>* detectParam = nullptr;

    std::unique_ptr<pb::PresetManager> presetManager;
    pb::HostLanguageUpdate hostLanguage;   // nach params: neue Namen an den Host nach einem Sprachwechsel

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalCompressorProcessor)
};
