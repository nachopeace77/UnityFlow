#include "PluginEditor.h"

namespace
{
    // Layout (in base 820 x 500 coordinates)
    const juce::Rectangle<int> rHeader   { 0,   0,  820, 56 };
    const juce::Rectangle<int> rInMeter  { 16,  64,  60, 424 };
    const juce::Rectangle<int> rOutMeter { 744, 64,  60, 424 };
    const juce::Rectangle<int> rHistory  { 84,  64, 652, 158 };
    const juce::Rectangle<int> rGainCard { 84,  230, 206, 166 };
    const juce::Rectangle<int> rTgtCard  { 298, 230, 224, 166 };
    const juce::Rectangle<int> rCtlCard  { 530, 230, 206, 166 };
    const juce::Rectangle<int> rKnobCard { 84,  404, 438, 84 };
    const juce::Rectangle<int> rBtnCard  { 530, 404, 206, 84 };
}

UnityFlowAudioProcessorEditor::UnityFlowAudioProcessorEditor (UnityFlowAudioProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      targetKnob (p.apvts, ParamIDs::target, "TARGET LEVEL", true, false),
      rangeKnob  (p.apvts, ParamIDs::range,  "RANGE"),
      gateKnob   (p.apvts, ParamIDs::gate,   "GATE"),
      outputKnob (p.apvts, ParamIDs::output, "OUTPUT", false, true),
      speedSeg   (p.apvts, ParamIDs::speed,  "RESPONSE"),
      modeSeg    (p.apvts, ParamIDs::mode,   "DETECTION")
{
    setOpaque (true);
    panel.setLookAndFeel (&lnf);
    panel.onPaint = [this] (juce::Graphics& g) { paintPanel (g); };
    addAndMakeVisible (panel);

    for (auto* c : std::initializer_list<juce::Component*> { &inMeter, &outMeter, &history, &gainDisplay,
                                                            &targetKnob, &rangeKnob, &gateKnob, &outputKnob,
                                                            &speedSeg, &modeSeg, &freezeButton, &bypassButton })
        panel.addAndMakeVisible (c);

    freezeButton.setClickingTogglesState (true);
    bypassButton.setClickingTogglesState (true);
    freezeButton.getProperties().set ("accent", (juce::int64) UF::accentB.getARGB());
    bypassButton.getProperties().set ("accent", (juce::int64) UF::red.getARGB());
    freezeButton.setTooltip ("Hold the current gain (learn, then lock)");

    freezeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::freeze, freezeButton);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::bypass, bypassButton);

    layoutPanel();

    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);

    setSize (baseWidth, baseHeight);
    startTimerHz (30);
}

UnityFlowAudioProcessorEditor::~UnityFlowAudioProcessorEditor()
{
    stopTimer();
    panel.setLookAndFeel (nullptr);
}

void UnityFlowAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (UF::bgBottom);
}

void UnityFlowAudioProcessorEditor::resized()
{
    const float scale = juce::jmin ((float) getWidth() / (float) baseWidth,
                                    (float) getHeight() / (float) baseHeight);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale (scale));
}

void UnityFlowAudioProcessorEditor::layoutPanel()
{
    inMeter.setBounds (rInMeter);
    outMeter.setBounds (rOutMeter);
    history.setBounds (rHistory);

    gainDisplay.setBounds (rGainCard.reduced (12, 14));
    targetKnob.setBounds (rTgtCard.reduced (8, 10));

    auto ctl = rCtlCard.reduced (12, 12);
    speedSeg.setBounds (ctl.removeFromTop (64));
    ctl.removeFromTop (12);
    modeSeg.setBounds (ctl.removeFromTop (64));

    auto knobs = rKnobCard.reduced (10, 12);
    const int kw = knobs.getWidth() / 3;
    rangeKnob.setBounds  (knobs.removeFromLeft (kw).reduced (4, 0));
    gateKnob.setBounds   (knobs.removeFromLeft (kw).reduced (4, 0));
    outputKnob.setBounds (knobs.reduced (4, 0));

    auto btns = rBtnCard.reduced (12, 0).withSizeKeepingCentre (rBtnCard.getWidth() - 24, 38);
    freezeButton.setBounds (btns.removeFromLeft (btns.getWidth() / 2).reduced (3, 0));
    bypassButton.setBounds (btns.reduced (3, 0));
}

void UnityFlowAudioProcessorEditor::paintPanel (juce::Graphics& g)
{
    using namespace juce;

    const auto b = Rectangle<float> (0.0f, 0.0f, (float) baseWidth, (float) baseHeight);

    // Background
    g.setGradientFill (ColourGradient (UF::bgTop, b.getCentreX(), 0.0f, UF::bgBottom, b.getCentreX(), b.getBottom(), false));
    g.fillRect (b);

    g.setGradientFill (ColourGradient (UF::accentA.withAlpha (0.07f), b.getCentreX(), 300.0f,
                                       Colours::transparentBlack, b.getCentreX() + 420.0f, 300.0f, true));
    g.fillRect (b);

    // Cards
    for (auto r : { rGainCard, rTgtCard, rCtlCard, rKnobCard, rBtnCard })
        UF::drawCard (g, r.toFloat(), 10.0f);

    // Header
    auto header = rHeader.toFloat().reduced (20.0f, 0.0f);

    // logo mark: a wave settling into a flat line
    {
        auto mark = header.removeFromLeft (34.0f).withSizeKeepingCentre (34.0f, 24.0f);
        Path wave;
        const int steps = 60;
        for (int i = 0; i <= steps; ++i)
        {
            const float t   = (float) i / (float) steps;
            const float amp = (1.0f - t) * (1.0f - t) * mark.getHeight() * 0.48f;
            const float x   = mark.getX() + t * mark.getWidth();
            const float y   = mark.getCentreY() + amp * std::sin (t * MathConstants<float>::twoPi * 2.5f);
            if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
        }
        ColourGradient wg (UF::accentB, mark.getX(), 0.0f, UF::accentA, mark.getRight(), 0.0f, false);
        g.setGradientFill (wg);
        g.strokePath (wave, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    header.removeFromLeft (12.0f);

    AttributedString title;
    title.append ("UNITY", UF::caps (24.0f, true).withExtraKerningFactor (0.10f), UF::text);
    title.append ("FLOW",  UF::caps (24.0f, false).withExtraKerningFactor (0.10f), UF::accentA);
    title.append ("   AUTO GAIN STAGING", UF::caps (10.5f, true), UF::textDim);
    title.setJustification (Justification::centredLeft);
    title.draw (g, header.withWidth (420.0f));

    // status
    auto status = header.removeFromRight (240.0f);
    g.setFont (UF::caps (10.5f));
    g.setColour (UF::textFaint);
    g.drawText ("v1.0", status.removeFromRight (34.0f), Justification::centredRight, false);
    status.removeFromRight (14.0f);

    auto statusTxt = status;
    g.setColour (statusColour);
    g.drawText (statusText, statusTxt, Justification::centredRight, false);

    GlyphArrangement ga;
    ga.addLineOfText (UF::caps (10.5f), statusText, 0.0f, 0.0f);
    const float txtW = ga.getBoundingBox (0, -1, true).getWidth();
    auto led = Rectangle<float> (8.0f, 8.0f).withCentre ({ status.getRight() - txtW - 14.0f, status.getCentreY() });
    const float glow = 0.25f + 0.25f * (0.5f + 0.5f * std::sin (pulse));
    g.setColour (statusColour.withAlpha (glow));
    g.fillEllipse (led.expanded (4.0f));
    g.setColour (statusColour);
    g.fillEllipse (led);

    // header divider
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), 0.0f, 0.0f,
                                       Colours::white.withAlpha (0.10f), b.getCentreX(), 0.0f, true));
    g.fillRect (16.0f, 56.0f, b.getWidth() - 32.0f, 1.0f);

    // footer hint
    g.setFont (UF::font (9.5f));
    g.setColour (UF::textFaint);
    g.drawText (String (CharPointer_UTF8 ("Insert first in the chain  \xc2\xb7  double-click a knob to reset")),
                Rectangle<float> (84.0f, 488.0f, 652.0f, 12.0f), Justification::centred, false);
}

void UnityFlowAudioProcessorEditor::timerCallback()
{
    const float in     = proc.meterIn.load();
    const float out    = proc.meterOut.load();
    const float gain   = proc.meterGain.load();
    const bool  gated  = proc.meterGated.load();

    const float target = proc.apvts.getRawParameterValue (ParamIDs::target)->load();
    const float range  = proc.apvts.getRawParameterValue (ParamIDs::range)->load();
    const bool  freeze = proc.apvts.getRawParameterValue (ParamIDs::freeze)->load() > 0.5f;
    const bool  bypass = proc.apvts.getRawParameterValue (ParamIDs::bypass)->load() > 0.5f;
    const int   mode   = (int) std::lround (proc.apvts.getRawParameterValue (ParamIDs::mode)->load());

    inMeter.setTarget (target);
    outMeter.setTarget (target);
    inMeter.setLevel (in);
    outMeter.setLevel (out);
    history.push (in, out, target);
    gainDisplay.set (gain, range, ! bypass);
    targetKnob.setSubtitle (mode == 1 ? "LUFS" : "dBFS RMS");

    juce::String newText;
    juce::Colour newColour;

    if (bypass)      { newText = "BYPASSED";            newColour = UF::red; }
    else if (freeze) { newText = "FROZEN";              newColour = UF::accentB; }
    else if (gated)  { newText = juce::String (juce::CharPointer_UTF8 ("HOLD  \xc2\xb7  BELOW GATE")); newColour = UF::amber; }
    else             { newText = "ADAPTING";            newColour = UF::accentA; }

    statusText = newText;
    statusColour = newColour;

    pulse += 0.18f;
    if (pulse > juce::MathConstants<float>::twoPi)
        pulse -= juce::MathConstants<float>::twoPi;

    panel.repaint (rHeader);
}
