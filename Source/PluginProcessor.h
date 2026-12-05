#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "UnityFlowEngine.h"

namespace ParamIDs
{
    inline constexpr const char* target = "target";
    inline constexpr const char* range  = "range";
    inline constexpr const char* gate   = "gate";
    inline constexpr const char* output = "output";
    inline constexpr const char* speed  = "speed";
    inline constexpr const char* mode   = "mode";
    inline constexpr const char* freeze = "freeze";
    inline constexpr const char* bypass = "bypass";
}

class UnityFlowAudioProcessor : public juce::AudioProcessor
{
public:
    UnityFlowAudioProcessor();
    ~UnityFlowAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "UnityFlow"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Meter values, written on the audio thread, read by the UI.
    std::atomic<float> meterIn   { -120.0f };
    std::atomic<float> meterOut  { -120.0f };
    std::atomic<float> meterGain { 0.0f };
    std::atomic<bool>  meterGated { true };

private:
    UnityFlowEngine engine;

    std::atomic<float>* pTarget = nullptr;
    std::atomic<float>* pRange  = nullptr;
    std::atomic<float>* pGate   = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pSpeed  = nullptr;
    std::atomic<float>* pMode   = nullptr;
    std::atomic<float>* pFreeze = nullptr;
    std::atomic<float>* pBypass = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnityFlowAudioProcessor)
};
