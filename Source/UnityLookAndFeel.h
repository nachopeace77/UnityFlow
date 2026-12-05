#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace UF
{
    inline const juce::Colour bgTop    { 0xff161b24 };
    inline const juce::Colour bgBottom { 0xff07080c };
    inline const juce::Colour card     { 0xff0f131a };
    inline const juce::Colour cardEdge { 0x16ffffff };
    inline const juce::Colour text     { 0xffe9eef6 };
    inline const juce::Colour textDim  { 0xff7c8696 };
    inline const juce::Colour textFaint{ 0xff454d5a };
    inline const juce::Colour accentA  { 0xff2ef2c9 }; // mint
    inline const juce::Colour accentB  { 0xff3aa8ff }; // azure
    inline const juce::Colour amber    { 0xffffb547 };
    inline const juce::Colour red      { 0xffff5a6a };

    inline juce::Font font (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (height).withStyle (bold ? "Bold" : "Regular"));
    }

    inline juce::Font caps (float height, bool bold = true)
    {
        return font (height, bold).withExtraKerningFactor (0.14f);
    }

    inline void drawCard (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
    {
        // drop shadow
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f).expanded (1.0f), radius + 1.0f);

        juce::ColourGradient grad (card.brighter (0.06f), r.getX(), r.getY(),
                                   card.darker (0.25f),   r.getX(), r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, radius);

        g.setColour (cardEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);

        // top highlight
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + radius, r.getRight() - radius);
    }
}

class UnityLookAndFeel : public juce::LookAndFeel_V4
{
public:
    UnityLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, UF::bgBottom);
        setColour (juce::TextButton::textColourOffId, UF::textDim);
        setColour (juce::TextButton::textColourOnId, UF::text);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float startAngle, float endAngle,
                           juce::Slider& slider) override
    {
        using namespace juce;

        auto bounds = Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (2.0f);
        const float size   = jmin (bounds.getWidth(), bounds.getHeight());
        const auto  centre = bounds.getCentre();
        const bool  big    = size > 100.0f;
        const bool  bipolar = (bool) slider.getProperties().getWithDefault ("bipolar", false);

        const float trackW = big ? 6.0f : 3.5f;
        const float arcR   = size * 0.5f - trackW;
        const float angle  = startAngle + sliderPos * (endAngle - startAngle);

        // ticks around big knob
        if (big)
        {
            for (int i = 0; i <= 24; ++i)
            {
                const float a  = startAngle + (float) i / 24.0f * (endAngle - startAngle);
                const float r1 = arcR + trackW * 0.5f + 3.0f;
                const float r2 = r1 + ((i % 6 == 0) ? 5.0f : 2.5f);
                g.setColour ((a <= angle + 0.001f ? UF::accentA.withAlpha (0.55f) : UF::textFaint.withAlpha (0.6f)));
                g.drawLine (Line<float> (centre.getPointOnCircumference (r1, a),
                                         centre.getPointOnCircumference (r2, a)), 1.2f);
            }
        }

        // track
        Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (Colour (0xff1b212b));
        g.strokePath (track, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));

        // value arc
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.01f)
        {
            Path value;
            value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f,
                                 jmin (from, angle), jmax (from, angle), true);

            ColourGradient grad (UF::accentB, centre.x - arcR, centre.y + arcR,
                                 UF::accentA, centre.x + arcR, centre.y - arcR, false);

            g.setGradientFill (grad);
            g.setOpacity (0.18f);
            g.strokePath (value, PathStrokeType (trackW * 2.6f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setOpacity (1.0f);
            g.setGradientFill (grad);
            g.strokePath (value, PathStrokeType (trackW, PathStrokeType::curved, PathStrokeType::rounded));
        }

        // knob body
        const float bodyR = arcR - trackW - (big ? 9.0f : 4.0f);
        auto body = Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);

        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillEllipse (body.translated (0.0f, big ? 5.0f : 2.5f).expanded (big ? 3.0f : 1.0f));

        ColourGradient bodyGrad (Colour (0xff2c3340), centre.x, body.getY(),
                                 Colour (0xff0d1016), centre.x, body.getBottom(), false);
        g.setGradientFill (bodyGrad);
        g.fillEllipse (body);

        // brushed inner face
        auto face = body.reduced (big ? 7.0f : 3.0f);
        ColourGradient faceGrad (Colour (0xff1d222c), centre.x, face.getY(),
                                 Colour (0xff141820), centre.x, face.getBottom(), false);
        g.setGradientFill (faceGrad);
        g.fillEllipse (face);

        g.setColour (Colours::white.withAlpha (0.10f));
        g.drawEllipse (body.reduced (0.5f), 1.0f);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawEllipse (face, 1.0f);

        // pointer
        const auto p1 = centre.getPointOnCircumference (bodyR * (big ? 0.62f : 0.35f), angle);
        const auto p2 = centre.getPointOnCircumference (bodyR * 0.86f, angle);
        g.setColour (UF::accentA.withAlpha (0.25f));
        g.drawLine (Line<float> (p1, p2), big ? 6.0f : 4.0f);
        g.setColour (UF::accentA);
        g.drawLine (Line<float> (p1, p2), big ? 2.4f : 1.8f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool highlighted, bool down) override
    {
        using namespace juce;

        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = b.getToggleState();
        const auto accent = Colour ((uint32) (int64) b.getProperties().getWithDefault ("accent", (int64) UF::accentA.getARGB()));
        const float radius = 6.0f;

        g.setColour (Colour (0xff0b0e13));
        g.fillRoundedRectangle (r, radius);

        if (on)
        {
            ColourGradient grad (accent.withAlpha (0.32f), r.getX(), r.getY(),
                                 accent.withAlpha (0.10f), r.getX(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, radius);
            g.setColour (accent.withAlpha (0.9f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.2f);
        }
        else
        {
            g.setColour (Colours::white.withAlpha (highlighted ? 0.06f : 0.025f));
            g.fillRoundedRectangle (r, radius);
            g.setColour (Colours::white.withAlpha (highlighted ? 0.18f : 0.09f));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        }

        if (down)
        {
            g.setColour (Colours::black.withAlpha (0.2f));
            g.fillRoundedRectangle (r, radius);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool) override
    {
        using namespace juce;

        const bool on = b.getToggleState();
        const auto accent = Colour ((uint32) (int64) b.getProperties().getWithDefault ("accent", (int64) UF::accentA.getARGB()));

        g.setFont (UF::caps (11.5f));
        g.setColour (on ? accent.brighter (0.4f) : (highlighted ? UF::text : UF::textDim));
        g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred, false);
    }
};
