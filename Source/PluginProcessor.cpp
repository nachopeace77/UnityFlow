#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::String dbText (float v, int)
{
    return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB";
}

juce::AudioProcessorValueTreeState::ParameterLayout UnityFlowProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray presetNames;
    for (const auto& p : kPresets)
        presetNames.add (p.name);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamIDs::preset, 1 }, "Preset", presetNames, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::targetAuto, 1 }, "Target Auto", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::target, 1 }, "Target",
                    NormalisableRange<float> (-42.0f, -6.0f, 0.1f), -18.0f,
                    AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::thrAuto, 1 }, "Threshold Auto", true));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ParamIDs::threshold, 1 }, "Threshold",
                    NormalisableRange<float> (-80.0f, -20.0f, 0.1f), -50.0f,
                    AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));
    return layout;
}

UnityFlowProcessor::UnityFlowProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "UnityFlowState", createLayout())
{
    pPreset     = apvts.getRawParameterValue (ParamIDs::preset);
    pTargetAuto = apvts.getRawParameterValue (ParamIDs::targetAuto);
    pTarget     = apvts.getRawParameterValue (ParamIDs::target);
    pThrAuto    = apvts.getRawParameterValue (ParamIDs::thrAuto);
    pThreshold  = apvts.getRawParameterValue (ParamIDs::threshold);
    pBypass     = apvts.getRawParameterValue (ParamIDs::bypass);
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ParamIDs::bypass));

    engine.prepare (44100.0, 2);
}

bool UnityFlowProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void UnityFlowProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
}

void UnityFlowProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    const int presetIndex = juce::jlimit (0, kNumPresets - 1, (int) std::lround (pPreset->load()));

    uf::Settings s;
    s.targetAuto = pTargetAuto->load() > 0.5f;
    s.targetDb   = pTarget->load();
    s.thrAuto    = pThrAuto->load() > 0.5f;
    s.thrDb      = pThreshold->load();
    s.style      = kPresets[presetIndex].style;
    s.rangeDb    = s.targetAuto ? kPresets[presetIndex].rangeDb : 24.0f;
    s.bypass     = pBypass->load() > 0.5f;

    const int numCh = juce::jmin (numIn, buffer.getNumChannels(), 2);
    if (numCh > 0)
        engine.process (buffer.getArrayOfWritePointers(), numCh, buffer.getNumSamples(), s);
}

void UnityFlowProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto& r = engine.readings;
    const bool locked = r.referenceLocked.load();
    state.setProperty ("refLocked", locked, nullptr);
    // Marks a lock this build knows was asked for with ANALYZE / RE-ANALYZE. Builds before
    // this marker locked the reference on their own when an instance started, so their
    // "refLocked" says nothing about what the user wanted (see setStateInformation).
    state.setProperty ("refLockUser", locked, nullptr);
    state.setProperty ("refDb", (double) r.referenceDb.load(), nullptr);
    state.setProperty ("refWeight", (double) engine.getReferenceWeight(), nullptr);
    state.setProperty ("autoClass", engine.getAutoClass(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void UnityFlowProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // Only a lock saved together with "refLockUser" was really requested. Older builds
            // locked every instance by themselves a few seconds after it started; restoring
            // that frozen reference made AUTO push every quieter section of the song up to
            // the level of the first seconds (up to +10 dB). Those sessions start adaptive.
            const bool locked = (bool) tree.getProperty ("refLocked", false)
                             && (bool) tree.getProperty ("refLockUser", false);
            const float refDb = (float) (double) tree.getProperty ("refDb", -150.0);
            const float weight = (float) (double) tree.getProperty ("refWeight", 1500.0);
            apvts.replaceState (tree);

            // A session saved with a learned reference keeps it: no new analysis.
            if (locked && refDb > -140.0f)
                engine.restoreReference (refDb, true, weight);
            // ... and the kind of sound AUTO detected (drums, bass, melodic)
            const int cls = (int) tree.getProperty ("autoClass", -1);
            if (cls >= 0)
                engine.restoreClass (cls);
        }
    }
}

juce::AudioProcessorEditor* UnityFlowProcessor::createEditor()
{
    return new UnityFlowEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UnityFlowProcessor();
}
