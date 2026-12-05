#pragma once

// Visual identity of UnityFlow (Peace Audio Labs)
//
// RULE (Windows host shutdown): no JUCE or system resource lives in a static or
// global object. Typefaces are owned by the open editor(s) through
// juce::SharedResourcePointer<Fonts>, declared in the editor BEFORE the
// LookAndFeel so they are destroyed after it. Colours below are plain values.

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace theme
{
// ---------------------------------------------------------------- colours
inline const juce::Colour bgTop    { 0xff161b24 };
inline const juce::Colour bgBottom { 0xff07080c };
inline const juce::Colour card     { 0xff0f131a };
inline const juce::Colour text     { 0xffe9eef6 };
inline const juce::Colour textMid  { 0xff9aa3b2 };
inline const juce::Colour textDim  { 0xff7c8696 };
inline const juce::Colour textFaint{ 0xff454d5a };
inline const juce::Colour accentA  { 0xff2ef2c9 };   // mint
inline const juce::Colour accentB  { 0xff3aa8ff };   // azure
inline const juce::Colour amber    { 0xffffb547 };
inline const juce::Colour red      { 0xffff5a6a };
inline const juce::Colour well     { 0xff07090d };
inline const juce::Colour button   { 0xff0b0e13 };

inline constexpr int baseWidth  = 820;
inline constexpr int baseHeight = 528;

// ---------------------------------------------------------------- fonts
struct Fonts
{
    Fonts()  { instance() = this; }
    ~Fonts() { if (instance() == this) instance() = nullptr; }

    static juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    /** Plain pointer: nothing to destroy when the DLL unloads. */
    static Fonts*& instance() noexcept
    {
        static Fonts* current = nullptr;
        return current;
    }

    static const Fonts& get()
    {
        jassert (instance() != nullptr);   // a SharedResourcePointer<Fonts> must be alive
        return *instance();
    }

    juce::Typeface::Ptr regular  = load (BinaryData::BarlowRegular_ttf,  BinaryData::BarlowRegular_ttfSize);
    juce::Typeface::Ptr medium   = load (BinaryData::BarlowMedium_ttf,   BinaryData::BarlowMedium_ttfSize);
    juce::Typeface::Ptr semibold = load (BinaryData::BarlowSemiBold_ttf, BinaryData::BarlowSemiBold_ttfSize);
    juce::Typeface::Ptr script   = load (BinaryData::AlluraRegular_ttf,  BinaryData::AlluraRegular_ttfSize);
};

/** CSS-like pixel size -> JUCE font (height = ascent + descent). */
inline juce::Font font (const juce::Typeface::Ptr& tf, float px, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions (tf).withHeight (px * 1.2f).withKerningFactor (tracking));
}
inline juce::Font regular (float px, float tr = 0.0f)  { return font (Fonts::get().regular, px, tr); }
inline juce::Font medium (float px, float tr = 0.0f)   { return font (Fonts::get().medium, px, tr); }
inline juce::Font bold (float px, float tr = 0.0f)     { return font (Fonts::get().semibold, px, tr); }
inline juce::Font caps (float px, float tr = 0.14f)    { return font (Fonts::get().semibold, px, tr); }
inline juce::Font script (float px)                    { return font (Fonts::get().script, px); }

inline float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

inline juce::String fmt1 (float v) { return juce::String (v, 1); }
inline juce::String signed1 (float v)
{
    if (std::abs (v) < 0.05f) return "0.0";
    return (v > 0 ? "+" : "") + juce::String (v, 1);
}

// ---------------------------------------------------------------- shapes
inline void drawCard (juce::Graphics& g, juce::Rectangle<float> r, float radius = 10.0f)
{
    using namespace juce;
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f).expanded (0.5f), radius);
    g.setGradientFill (ColourGradient (Colour (0xff141921), r.getX(), r.getY(),
                                       Colour (0xff0b0e13), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (Colours::white.withAlpha (0.086f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

inline void drawPill (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour accent, bool hover, float radius = 6.0f)
{
    using namespace juce;
    g.setColour (button);
    g.fillRoundedRectangle (r, radius);
    if (on)
    {
        g.setGradientFill (ColourGradient (accent.withAlpha (0.32f), r.getX(), r.getY(),
                                           accent.withAlpha (0.10f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
        g.setColour (accent);
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }
    else
    {
        g.setColour (Colours::white.withAlpha (hover ? 0.18f : 0.09f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
    }
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float a)
{
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

inline constexpr float knobStart = juce::MathConstants<float>::pi * 1.25f;
inline constexpr float knobEnd   = juce::MathConstants<float>::pi * 2.75f;

/** The rotary knob of the design (value arc, ticks on big knobs, body, pointer). */
inline void drawKnob (juce::Graphics& g, juce::Point<float> centre, float size, float pos)
{
    using namespace juce;
    pos = jlimit (0.0f, 1.0f, pos);
    const bool big = size > 100.0f;
    const float tw = big ? 6.0f : 3.5f;
    const float r = size * 0.5f - tw;
    const float ang = knobStart + pos * (knobEnd - knobStart);

    if (big)
    {
        for (int i = 0; i <= 24; ++i)
        {
            const float a = knobStart + (float) i / 24.0f * (knobEnd - knobStart);
            const float r1 = r + tw * 0.5f + 3.0f, r2 = r1 + ((i % 6 == 0) ? 5.0f : 2.5f);
            g.setColour (a <= ang + 0.001f ? accentA : Colour (0x99454d5a));
            g.drawLine (Line<float> (polar (centre, r1, a), polar (centre, r2, a)), 1.2f);
        }
    }

    Path track;
    track.addCentredArc (centre.x, centre.y, r, r, 0.0f, knobStart, knobEnd, true);
    g.setColour (Colour (0xff1b212b));
    g.strokePath (track, PathStrokeType (tw, PathStrokeType::curved, PathStrokeType::rounded));

    if (ang - knobStart > 0.01f)
    {
        Path value;
        value.addCentredArc (centre.x, centre.y, r, r, 0.0f, knobStart, ang, true);
        ColourGradient grad (accentB, centre.x - r, centre.y + r, accentA, centre.x + r, centre.y - r, false);
        g.setGradientFill (grad);
        g.setOpacity (0.18f);
        g.strokePath (value, PathStrokeType (tw * 2.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setOpacity (1.0f);
        g.setGradientFill (grad);
        g.strokePath (value, PathStrokeType (tw, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float bodyR = r - tw - (big ? 9.0f : 4.0f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillEllipse (Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre)
                       .translated (0.0f, big ? 5.0f : 2.5f).expanded (big ? 3.0f : 1.0f));
    auto body = Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre);
    g.setGradientFill (ColourGradient (Colour (0xff2c3340), centre.x, body.getY(), Colour (0xff0d1016), centre.x, body.getBottom(), false));
    g.fillEllipse (body);
    auto face = body.reduced (big ? 7.0f : 3.0f);
    g.setGradientFill (ColourGradient (Colour (0xff1d222c), centre.x, face.getY(), Colour (0xff141820), centre.x, face.getBottom(), false));
    g.fillEllipse (face);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawEllipse (body.reduced (0.5f), 1.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawEllipse (face, 1.0f);

    const auto p1 = polar (centre, bodyR * (big ? 0.76f : 0.35f), ang);
    const auto p2 = polar (centre, bodyR * 0.86f, ang);
    g.setColour (accentA.withAlpha (0.25f));
    g.drawLine (Line<float> (p1, p2), big ? 6.0f : 4.0f);
    g.setColour (accentA);
    g.drawLine (Line<float> (p1, p2), big ? 2.4f : 1.8f);
}
} // namespace theme
