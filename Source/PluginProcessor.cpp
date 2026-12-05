#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::String dbString (float v, int)
{
    return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
}

juce::AudioProcessorValueTreeState::ParameterLayout UnityFlowAudioProcessor::createLayout()
{
    using namespace juce;

    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::target, 1 }, "Target",
        NormalisableRange<float> (-30.0f, -6.0f, 0.1f), -18.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbString)));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::range, 1 }, "Range",
        NormalisableRange<float> (0.0f, 24.0f, 0.1f), 12.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float v, int) { return String::fromUTF8 ("\xc2\xb1") + String (v, 1) + " dB"; })));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::gate, 1 }, "Gate",
        NormalisableRange<float> (-80.0f, -20.0f, 0.5f), -50.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbString)));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { ParamIDs::output, 1 }, "Output",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbString)));

    params.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamIDs::speed, 1 }, "Speed", StringArray { "Slow", "Medium", "Fast" }, 1));

    params.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { ParamIDs::mode, 1 }, "Detection", StringArray { "RMS", "LUFS" }, 0));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::freeze, 1 }, "Freeze", false));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));

    return { params.begin(), params.end() };
}

UnityFlowAudioProcessor::UnityFlowAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "UnityFlowState", createLayout())
{
    pTarget = apvts.getRawParameterValue (ParamIDs::target);
    pRange  = apvts.getRawParameterValue (ParamIDs::range);
    pGate   = apvts.getRawParameterValue (ParamIDs::gate);
    pOutput = apvts.getRawParameterValue (ParamIDs::output);
    pSpeed  = apvts.getRawParameterValue (ParamIDs::speed);
    pMode   = apvts.getRawParameterValue (ParamIDs::mode);
    pFreeze = apvts.getRawParameterValue (ParamIDs::freeze);
    pBypass = apvts.getRawParameterValue (ParamIDs::bypass);
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ParamIDs::bypass));
}

bool UnityFlowAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void UnityFlowAudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));
    setLatencySamples (0);
}

void UnityFlowAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    UnityFlowEngine::Params p;
    p.targetDb = pTarget->load();
    p.rangeDb  = pRange->load();
    p.gateDb   = pGate->load();
    p.outputDb = pOutput->load();
    p.speed    = (int) std::lround (pSpeed->load());
    p.mode     = (int) std::lround (pMode->load());
    p.freeze   = pFreeze->load() > 0.5f;
    p.bypass   = pBypass->load() > 0.5f;

    const int numCh = juce::jmin (numIn, buffer.getNumChannels());
    engine.process (buffer.getArrayOfWritePointers(), numCh, buffer.getNumSamples(), p);

    const float in = engine.getInputLevelDb();
    meterIn.store (in);
    meterGain.store (engine.getGainDb());
    meterOut.store (in + engine.getAppliedDb());
    meterGated.store (engine.isGated());
}

void UnityFlowAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void UnityFlowAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* UnityFlowAudioProcessor::createEditor()
{
    return new UnityFlowAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UnityFlowAudioProcessor();
}
