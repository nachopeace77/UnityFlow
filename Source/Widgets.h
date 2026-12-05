#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "UnityLookAndFeel.h"

//==============================================================================
/** Rotary knob with title + value text. Big knobs show the value in their centre. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
          const juce::String& titleText, bool isBig = false, bool isBipolar = false)
        : title (titleText), big (isBig)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                    juce::MathConstants<float>::pi * 2.75f, true);
        slider.getProperties().set ("bipolar", isBipolar);
        slider.setMouseDragSensitivity (big ? 320 : 220);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (slider);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramID, slider);

        if (auto* p = state.getParameter (paramID))
            slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));

        slider.onValueChange = [this] { repaint(); };
    }

    void setSubtitle (const juce::String& s)
    {
        if (s != subtitle) { subtitle = s; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();

        if (big)
        {
            g.setFont (UF::caps (11.0f));
            g.setColour (UF::textDim);
            g.drawText (title, r.removeFromTop (18.0f), juce::Justification::centred, false);
        }
        else
        {
            auto text = r.withTrimmedLeft ((float) getHeight());
            auto top = text.removeFromTop (text.getHeight() * 0.5f);
            g.setFont (UF::caps (10.5f));
            g.setColour (UF::textDim);
            g.drawText (title, top.withTrimmedBottom (1.0f), juce::Justification::bottomLeft, false);
            g.setFont (UF::font (14.0f, true));
            g.setColour (UF::text);
            g.drawText (slider.getTextFromValue (slider.getValue()), text.withTrimmedTop (2.0f),
                        juce::Justification::topLeft, false);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! big)
            return;

        auto knobArea = slider.getBounds().toFloat();
        auto c = knobArea.getCentre();

        auto valueText = slider.getTextFromValue (slider.getValue()).upToFirstOccurrenceOf (" dB", false, false);
        g.setFont (UF::font (24.0f, true));
        g.setColour (UF::text);
        g.drawText (valueText, juce::Rectangle<float> (120.0f, 28.0f).withCentre (c.translated (0.0f, -6.0f)),
                    juce::Justification::centred, false);

        g.setFont (UF::caps (9.5f));
        g.setColour (UF::accentA.withAlpha (0.85f));
        g.drawText (subtitle, juce::Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0.0f, 16.0f)),
                    juce::Justification::centred, false);
    }

    void resized() override
    {
        auto r = getLocalBounds();

        if (big)
        {
            r.removeFromTop (18);
            const int s = juce::jmin (r.getWidth(), r.getHeight());
            slider.setBounds (r.withSizeKeepingCentre (s, s));
        }
        else
        {
            slider.setBounds (r.removeFromLeft (getHeight()).reduced (2));
        }
    }

private:
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::String title, subtitle;
    bool big = false;
};

//==============================================================================
/** Segmented selector bound to an AudioParameterChoice. */
class SegmentedControl : public juce::Component
{
public:
    SegmentedControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramID,
                      const juce::String& titleText)
        : title (titleText)
    {
        auto* param  = state.getParameter (paramID);
        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (param);
        jassert (choice != nullptr);

        if (choice != nullptr)
        {
            for (int i = 0; i < choice->choices.size(); ++i)
            {
                auto* b = buttons.add (new juce::TextButton (choice->choices[i].toUpperCase()));
                b->onClick = [this, i] { if (attachment) attachment->setValueAsCompleteGesture ((float) i); };
                addAndMakeVisible (b);
            }
        }

        if (param != nullptr)
        {
            attachment = std::make_unique<juce::ParameterAttachment> (*param,
                [this] (float v) { setSelected ((int) std::lround (v)); }, nullptr);
            attachment->sendInitialUpdate();
        }
    }

    void paint (juce::Graphics& g) override
    {
        g.setFont (UF::caps (10.5f));
        g.setColour (UF::textDim);
        g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromTop (22);
        r = r.removeFromTop (32);

        const int n = buttons.size();
        if (n == 0) return;

        const int gap = 5;
        const int w = (r.getWidth() - gap * (n - 1)) / n;

        for (int i = 0; i < n; ++i)
            buttons[i]->setBounds (r.getX() + i * (w + gap), r.getY(), w, r.getHeight());
    }

private:
    void setSelected (int idx)
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
    }

    juce::String title;
    juce::OwnedArray<juce::TextButton> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

//==============================================================================
/** Vertical LED-style level meter with peak hold and target marker. */
class LevelMeter : public juce::Component
{
public:
    explicit LevelMeter (juce::String titleText) : title (std::move (titleText)) {}

    void setLevel (float db)
    {
        db = juce::jlimit (minDb - 1.0f, 3.0f, db);
        display = db > display ? display + (db - display) * 0.6f
                               : display + (db - display) * 0.12f;

        if (db > peak) { peak = db; hold = 40; }
        else if (--hold < 0) peak = juce::jmax (minDb, peak - 0.5f);

        repaint();
    }

    void setTarget (float db) { target = db; }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();

        UF::drawCard (g, r, 10.0f);
        r = r.reduced (8.0f, 10.0f);

        g.setFont (UF::caps (10.5f));
        g.setColour (UF::textDim);
        g.drawText (title, r.removeFromTop (16.0f), Justification::centred, false);

        auto valueArea = r.removeFromBottom (18.0f);
        g.setFont (UF::font (12.5f, true));
        g.setColour (UF::text);
        g.drawText (display <= minDb ? String::fromUTF8 ("-\xe2\x88\x9e") : String (display, 1),
                    valueArea, Justification::centred, false);

        r.removeFromTop (6.0f);
        r.removeFromBottom (6.0f);

        auto scale = r.removeFromLeft (20.0f);
        auto bar = r.reduced (2.0f, 0.0f);

        // scale
        g.setFont (UF::font (9.0f));
        for (float d : { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f })
        {
            const float yy = yFor (d, bar);
            g.setColour (UF::textFaint);
            g.drawText (String ((int) -d), Rectangle<float> (scale.getX(), yy - 6.0f, scale.getWidth() - 2.0f, 12.0f),
                        Justification::centredRight, false);
        }

        // bar background
        g.setColour (Colour (0xff07090d));
        g.fillRoundedRectangle (bar, 3.0f);

        // fill
        const float yTop = yFor (display, bar);
        auto fill = bar.withTop (yTop);

        if (fill.getHeight() > 0.5f)
        {
            ColourGradient grad (UF::accentB, 0.0f, bar.getBottom(), UF::red, 0.0f, bar.getY(), false);
            grad.addColour (0.55, UF::accentA);
            grad.addColour (0.80, UF::accentA.interpolatedWith (UF::amber, 0.4f));
            grad.addColour (0.92, UF::amber);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (fill, 3.0f);

            // LED segmentation
            g.setColour (Colour (0xff07090d).withAlpha (0.85f));
            for (float yy = bar.getBottom() - 3.0f; yy > yTop; yy -= 3.0f)
                g.fillRect (bar.getX(), yy, bar.getWidth(), 1.0f);
        }

        // peak hold
        if (peak > minDb)
        {
            g.setColour (UF::text.withAlpha (0.9f));
            g.fillRect (bar.getX(), yFor (peak, bar) - 1.0f, bar.getWidth(), 2.0f);
        }

        // target marker
        const float ty = yFor (target, bar);
        g.setColour (Colours::white.withAlpha (0.75f));
        Path tri;
        tri.addTriangle (bar.getRight() + 1.0f, ty, bar.getRight() + 6.0f, ty - 4.0f, bar.getRight() + 6.0f, ty + 4.0f);
        g.fillPath (tri);
        g.setColour (Colours::white.withAlpha (0.35f));
        g.drawHorizontalLine ((int) ty, bar.getX(), bar.getRight());
    }

private:
    float yFor (float db, juce::Rectangle<float> bar) const
    {
        const float n = juce::jlimit (0.0f, 1.0f, (db - minDb) / (0.0f - minDb));
        return bar.getBottom() - n * bar.getHeight();
    }

    juce::String title;
    static constexpr float minDb = -60.0f;
    float display = -60.0f, peak = -60.0f, target = -18.0f;
    int hold = 0;
};

//==============================================================================
/** Scrolling history: input level vs. balanced output vs. target. */
class HistoryView : public juce::Component
{
public:
    HistoryView()
    {
        inH.fill (-100.0f);
        outH.fill (-100.0f);
    }

    void push (float in, float out, float tgt)
    {
        inH[(size_t) write]  = in;
        outH[(size_t) write] = out;
        write = (write + 1) % N;
        target = tgt;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto full = getLocalBounds().toFloat();
        UF::drawCard (g, full, 10.0f);

        auto r = full.reduced (14.0f, 12.0f);
        auto header = r.removeFromTop (16.0f);

        g.setFont (UF::caps (10.5f));
        g.setColour (UF::textDim);
        g.drawText ("LEVEL HISTORY", header, Justification::centredLeft, false);

        // legend
        auto legend = header.removeFromRight (230.0f);
        auto drawKey = [&] (Rectangle<float> a, Colour c, const String& t)
        {
            g.setColour (c);
            g.fillRoundedRectangle (a.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 3.0f), 1.5f);
            a.removeFromLeft (6.0f);
            g.setColour (UF::textDim);
            g.drawText (t, a, Justification::centredLeft, false);
        };
        drawKey (legend.removeFromLeft (75.0f), UF::textDim.withAlpha (0.7f), "INPUT");
        drawKey (legend.removeFromLeft (80.0f), UF::accentA, "OUTPUT");
        drawKey (legend, Colours::white.withAlpha (0.6f), "TARGET");

        r.removeFromTop (6.0f);
        auto plot = r.withTrimmedRight (30.0f);

        // grid
        g.setFont (UF::font (9.0f));
        for (int d = 0; d >= -48; d -= 12)
        {
            const float yy = yFor ((float) d, plot);
            g.setColour (Colours::white.withAlpha (0.05f));
            g.drawHorizontalLine ((int) yy, plot.getX(), plot.getRight());
            g.setColour (UF::textFaint);
            g.drawText (String (d), Rectangle<float> (plot.getRight() + 4.0f, yy - 6.0f, 26.0f, 12.0f),
                        Justification::centredLeft, false);
        }

        auto xFor = [&] (int i) { return plot.getX() + (float) i * plot.getWidth() / (float) (N - 1); };

        // input (filled area)
        Path inArea, inLine;
        inArea.startNewSubPath (plot.getX(), plot.getBottom());
        for (int i = 0; i < N; ++i)
        {
            const float yy = yFor (inH[(size_t) ((write + i) % N)], plot);
            inArea.lineTo (xFor (i), yy);
            if (i == 0) inLine.startNewSubPath (xFor (i), yy); else inLine.lineTo (xFor (i), yy);
        }
        inArea.lineTo (plot.getRight(), plot.getBottom());
        inArea.closeSubPath();

        g.setGradientFill (ColourGradient (UF::textDim.withAlpha (0.18f), 0.0f, plot.getY(),
                                           UF::textDim.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        g.fillPath (inArea);
        g.setColour (UF::textDim.withAlpha (0.55f));
        g.strokePath (inLine, PathStrokeType (1.2f));

        // target
        const float ty = yFor (target, plot);
        const float dashes[] = { 5.0f, 4.0f };
        g.setColour (Colours::white.withAlpha (0.45f));
        g.drawDashedLine (Line<float> (plot.getX(), ty, plot.getRight(), ty), dashes, 2, 1.0f);

        // output (glowing line)
        Path outLine;
        for (int i = 0; i < N; ++i)
        {
            const float yy = yFor (outH[(size_t) ((write + i) % N)], plot);
            if (i == 0) outLine.startNewSubPath (xFor (i), yy); else outLine.lineTo (xFor (i), yy);
        }

        ColourGradient og (UF::accentB, plot.getX(), 0.0f, UF::accentA, plot.getRight(), 0.0f, false);
        g.setGradientFill (og);
        g.setOpacity (0.15f);
        g.strokePath (outLine, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setOpacity (1.0f);
        g.setGradientFill (og);
        g.strokePath (outLine, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

private:
    static float yFor (float db, juce::Rectangle<float> plot)
    {
        const float n = juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        return plot.getBottom() - n * plot.getHeight();
    }

    static constexpr int N = 300;
    std::array<float, N> inH {}, outH {};
    int write = 0;
    float target = -18.0f;
};

//==============================================================================
/** Big readout of the gain currently applied, with a bipolar bar. */
class GainDisplay : public juce::Component
{
public:
    void set (float gainDb, float rangeDb, bool active)
    {
        gain = gainDb;
        range = juce::jmax (0.1f, rangeDb);
        isActive = active;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat();

        g.setFont (UF::caps (11.0f));
        g.setColour (UF::textDim);
        g.drawText ("GAIN APPLIED", r.removeFromTop (18.0f), Justification::centred, false);

        const Colour c = gain >= 0.0f ? UF::accentA : UF::amber;

        auto num = r.removeFromTop (r.getHeight() * 0.62f);
        String txt = (gain > 0.05f ? "+" : "") + String (gain, 1);
        g.setFont (UF::font (40.0f, true));
        g.setColour (isActive ? UF::text : UF::textDim);
        g.drawText (txt, num.withTrimmedBottom (12.0f), Justification::centred, false);
        g.setFont (UF::caps (11.0f));
        g.setColour (c.withAlpha (isActive ? 1.0f : 0.5f));
        g.drawText (gain >= 0.0f ? "dB  BOOST" : "dB  CUT", num.removeFromBottom (16.0f), Justification::centred, false);

        // bipolar bar
        auto bar = r.withSizeKeepingCentre (r.getWidth() - 24.0f, 8.0f);
        g.setColour (Colour (0xff07090d));
        g.fillRoundedRectangle (bar, 4.0f);

        const float cx = bar.getCentreX();
        const float n  = jlimit (-1.0f, 1.0f, gain / range);
        const float x2 = cx + n * bar.getWidth() * 0.5f;
        auto fill = Rectangle<float> (jmin (cx, x2), bar.getY(), std::abs (x2 - cx), bar.getHeight());

        g.setColour (c.withAlpha (0.25f));
        g.fillRoundedRectangle (fill.expanded (0.0f, 3.0f), 4.0f);
        g.setColour (c);
        g.fillRoundedRectangle (fill, 4.0f);

        g.setColour (Colours::white.withAlpha (0.6f));
        g.fillRect (cx - 0.5f, bar.getY() - 4.0f, 1.0f, bar.getHeight() + 8.0f);

        g.setFont (UF::font (9.0f));
        g.setColour (UF::textFaint);
        auto labels = bar.translated (0.0f, 12.0f).withHeight (12.0f);
        g.drawText ("-" + String (range, 0), labels, Justification::centredLeft, false);
        g.drawText ("0", labels, Justification::centred, false);
        g.drawText ("+" + String (range, 0), labels, Justification::centredRight, false);
    }

private:
    float gain = 0.0f, range = 12.0f;
    bool isActive = true;
};
