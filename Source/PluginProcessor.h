#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/UnityEngine.h"

namespace ParamIDs
{
    inline constexpr const char* preset     = "preset";
    inline constexpr const char* targetAuto = "targetAuto";
    inline constexpr const char* target     = "target";
    inline constexpr const char* thrAuto    = "thresholdAuto";
    inline constexpr const char* threshold  = "threshold";
    inline constexpr const char* bypass     = "bypass";
}

/** Presets: grouped list, each one sets the engine's response style and range. */
struct PresetInfo
{
    const char* name;
    const char* group;   // nullptr = no group (Default)
    int style;           // 0 AUTO (detects the sound), 3 drums
    float rangeDb;
    const char* nameEs;  // Spanish display name (UTF-8)
    const char* groupEs;
};

inline constexpr PresetInfo kPresets[] = {
    // style 0 = AUTO: the plug-in detects the kind of sound by itself (sustained, note by
    // note, pads) and levels it accordingly. Presets only set how far it may correct.
    { "Default",        nullptr,              0, 10.0f, "Est\xc3\xa1ndar", nullptr },
    { "Rap Vocal",      "VOCALS",             0, 12.0f, "Voz de rap", "VOCES" },
    { "Sung Vocal",     "VOCALS",             0, 10.0f, "Voz cantada", "VOCES" },
    { "Backing Vocals", "VOCALS",             0,  9.0f, "Coros", "VOCES" },
    { "Kick",           "DRUMS & PERCUSSION", 3,  4.0f, "Bombo", "BATER\xc3\x8d" "A Y PERCUSI\xc3\x93N" },
    { "Snare",          "DRUMS & PERCUSSION", 3,  4.0f, "Caja", "BATER\xc3\x8d" "A Y PERCUSI\xc3\x93N" },
    { "Hi-Hat",         "DRUMS & PERCUSSION", 3,  4.0f, "Hi-Hat", "BATER\xc3\x8d" "A Y PERCUSI\xc3\x93N" },
    { "Percussion",     "DRUMS & PERCUSSION", 3,  4.0f, "Percusi\xc3\xb3n", "BATER\xc3\x8d" "A Y PERCUSI\xc3\x93N" },
    { "Bass / 808",     "INSTRUMENTS",        0, 10.0f, "Bajo / 808", "INSTRUMENTOS" },
    { "Pads",           "INSTRUMENTS",        0,  8.0f, "Pads", "INSTRUMENTOS" },
    { "Rhythm Guitar",  "INSTRUMENTS",        0, 10.0f, "Guitarra r\xc3\xadtmica", "INSTRUMENTOS" },
    { "Lead Guitar",    "INSTRUMENTS",        0, 10.0f, "Guitarra l\xc3\xad" "der", "INSTRUMENTOS" },
    { "Plucks",         "INSTRUMENTS",        0, 12.0f, "Plucks", "INSTRUMENTOS" },
    { "Strings / Violin", "INSTRUMENTS",      0, 12.0f, "Cuerdas / Viol\xc3\xadn", "INSTRUMENTOS" },   // added last: saved sessions keep their preset
};
inline constexpr int kNumPresets = (int) (sizeof (kPresets) / sizeof (kPresets[0]));

class UnityFlowProcessor : public juce::AudioProcessor
{
public:
    UnityFlowProcessor();
    ~UnityFlowProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 0.3; }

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
    uf::Engine engine;

    uf::Readings& readings() noexcept { return engine.readings; }
    void requestAnalyze() noexcept    { engine.requestAnalyze(); }
    void cancelAnalyze() noexcept     { engine.cancelAnalyze(); }

private:
    std::atomic<float>* pPreset = nullptr;
    std::atomic<float>* pTargetAuto = nullptr;
    std::atomic<float>* pTarget = nullptr;
    std::atomic<float>* pThrAuto = nullptr;
    std::atomic<float>* pThreshold = nullptr;
    std::atomic<float>* pBypass = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnityFlowProcessor)
};
