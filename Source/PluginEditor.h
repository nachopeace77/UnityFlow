#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UnityLookAndFeel.h"
#include "Widgets.h"

class UnityFlowAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit UnityFlowAudioProcessorEditor (UnityFlowAudioProcessor&);
    ~UnityFlowAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth  = 820;
    static constexpr int baseHeight = 500;

private:
    void timerCallback() override;
    void paintPanel (juce::Graphics&);
    void layoutPanel();

    struct Panel : public juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;
        void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
    };

    UnityFlowAudioProcessor& proc;
    UnityLookAndFeel lnf;
    Panel panel;

    LevelMeter  inMeter  { "IN" };
    LevelMeter  outMeter { "OUT" };
    HistoryView history;
    GainDisplay gainDisplay;

    Knob targetKnob;
    Knob rangeKnob;
    Knob gateKnob;
    Knob outputKnob;

    SegmentedControl speedSeg;
    SegmentedControl modeSeg;

    juce::TextButton freezeButton { "FREEZE" };
    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAtt, bypassAtt;

    juce::String statusText { "ADAPTING" };
    juce::Colour statusColour { UF::accentA };
    float pulse = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnityFlowAudioProcessorEditor)
};
