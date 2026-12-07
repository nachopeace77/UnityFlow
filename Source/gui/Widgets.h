#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <functional>
#include "Theme.h"

// All widgets draw at the design's 820 x 528 coordinates (the editor scales them).

//==============================================================================
/** Toggle "pill" (AUTO / MANUAL, LEVEL / GAIN ...). */
class PillButton : public juce::Button
{
public:
    explicit PillButton (juce::Colour accentColour, float fontPx = 8.5f)
        : juce::Button ({}), accent (accentColour), px (fontPx) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        theme::drawPill (g, r, getToggleState(), accent, over || down);
        auto f = theme::caps (px, 0.1f);
        for (float s = px; s > 6.0f && theme::textWidth (f, getButtonText()) > (float) getWidth() - 8.0f; s -= 0.5f)
            f = theme::caps (s - 0.5f, 0.1f);                      // longer words (Spanish) always fit
        g.setFont (f);
        g.setColour (getToggleState() ? accent.brighter (0.3f) : (over ? theme::text : theme::textDim));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
    float px;
};

//==============================================================================
/** Header preset selector. */
class PresetButton : public juce::Button
{
public:
    PresetButton() : juce::Button ("Presets") {}

    void setPresetName (const juce::String& n) { if (n != name) { name = n; repaint(); } }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        theme::drawPill (g, r, false, theme::accentA, over || down || open);
        if (open)
        {
            g.setColour (theme::accentA);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        }
        auto t = getLocalBounds().reduced (10, 0);
        g.setFont (theme::caps (9.0f, 0.14f));
        g.setColour (theme::textDim);
        const juce::String label ("PRESET");
        g.drawText (label, t, juce::Justification::centredLeft, false);
        const float lw = theme::textWidth (theme::caps (9.0f, 0.14f), label) + 6.0f;
        g.setFont (theme::bold (11.0f, 0.02f));
        g.setColour (theme::text);
        g.drawText (name, t.withTrimmedLeft ((int) lw).withTrimmedRight (12), juce::Justification::centredLeft, true);
        // chevron
        juce::Path p;
        const float cx = (float) getWidth() - 15.0f, cy = getHeight() * 0.5f;
        p.addTriangle (cx - 3.5f, cy - 1.5f, cx + 3.5f, cy - 1.5f, cx, cy + 2.5f);
        g.setColour (theme::textDim);
        g.fillPath (p);
    }

    bool open = false;

private:
    juce::String name { "Default" };
};

//==============================================================================
/** Small power-icon bypass button. */
class BypassButton : public juce::Button
{
public:
    BypassButton() : juce::Button ("Bypass")
    {
        setClickingTogglesState (true);
        setTooltip ("Bypass");
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool on = getToggleState();
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        theme::drawPill (g, r, on, theme::red, over || down);
        const auto c = r.getCentre();
        const float rad = 5.4f;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y + 0.5f, rad, rad, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        arc.startNewSubPath (c.x, c.y - 6.5f);
        arc.lineTo (c.x, c.y - 0.5f);
        g.setColour (on ? theme::red.brighter (0.3f) : (over ? theme::text : theme::textDim));
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

//==============================================================================
/** Small settings (gear) button: language, tutorial. */
class GearButton : public juce::Button
{
public:
    GearButton() : juce::Button ("Settings") {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace juce;
        const auto c = getLocalBounds().toFloat().getCentre();
        const float ro = 7.2f, ri = 5.2f;
        Path gear;
        for (int i = 0; i < 16; ++i)
        {
            const float a0 = (float) i / 16.0f * MathConstants<float>::twoPi;
            const float r = (i % 2 == 0) ? ro : ri;
            const float a1 = a0 + MathConstants<float>::twoPi / 16.0f;
            const auto p0 = theme::polar (c, r, a0), p1 = theme::polar (c, r, a1);
            if (i == 0) gear.startNewSubPath (p0); else gear.lineTo (p0);
            gear.lineTo (p1);
        }
        gear.closeSubPath();
        gear.addEllipse (Rectangle<float> (5.0f, 5.0f).withCentre (c));
        gear.setUsingNonZeroWinding (false);
        g.setColour (over || down ? theme::accentA : theme::textMid);
        g.fillPath (gear);
    }
};

//==============================================================================
/** Rotary knob bound to a value parameter plus an AUTO switch parameter.
    In AUTO it shows the engine's automatic value; dragging switches to manual,
    double-click returns to AUTO. */
class AutoKnob : public juce::Component,
                 public juce::SettableTooltipClient
{
public:
    AutoKnob (juce::RangedAudioParameter& valueParam, juce::RangedAudioParameter& autoParam, float minV, float maxV)
        : minValue (minV), maxValue (maxV),
          valueAtt (valueParam, [this] (float v) { manualValue = v; repaint(); }, nullptr),
          autoAtt (autoParam, [this] (float v) { autoOn = v > 0.5f; repaint(); }, nullptr)
    {
        valueAtt.sendInitialUpdate();
        autoAtt.sendInitialUpdate();
        setRepaintsOnMouseActivity (false);
    }

    std::function<float()> autoValue;

    bool isAuto() const noexcept { return autoOn; }
    float getDisplayValue() const { return (autoOn && autoValue) ? autoValue() : manualValue; }

    void refresh() { if (autoOn) repaint(); }

    void paint (juce::Graphics& g) override
    {
        const float size = (float) juce::jmin (getWidth(), getHeight());
        const float pos = (getDisplayValue() - minValue) / (maxValue - minValue);
        theme::drawKnob (g, getLocalBounds().toFloat().getCentre(), size, pos);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        dragStart = getDisplayValue();
        dragging = false;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging)
        {
            if (std::abs (e.getDistanceFromDragStartY()) < 3 && std::abs (e.getDistanceFromDragStartX()) < 3)
                return;
            dragging = true;
            if (autoOn)
                autoAtt.setValueAsCompleteGesture (0.0f);
            valueAtt.beginGesture();
        }
        const float span = maxValue - minValue;
        const float sens = e.mods.isShiftDown() ? 1200.0f : 240.0f;
        const float delta = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * span / sens;
        valueAtt.setValueAsPartOfGesture (juce::jlimit (minValue, maxValue, dragStart + delta));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging)
            valueAtt.endGesture();
        dragging = false;
    }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        autoAtt.setValueAsCompleteGesture (1.0f);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        // In AUTO the wheel never switches to manual (scrolling the DAW over the window
        // must not change the mode): only a drag does. Pass the scroll on to the host.
        if (autoOn)
        {
            Component::mouseWheelMove (e, w);
            return;
        }
        const float step = (maxValue - minValue) / (w.isSmooth ? 400.0f : 60.0f);
        valueAtt.setValueAsCompleteGesture (juce::jlimit (minValue, maxValue,
                                            getDisplayValue() + (w.deltaY > 0 ? step : -step)));
    }

private:
    float minValue, maxValue;
    float manualValue = 0.0f;
    bool autoOn = true;
    float dragStart = 0.0f;
    bool dragging = false;
    juce::ParameterAttachment valueAtt, autoAtt;
};

//==============================================================================
/** bx-style meter: two channels, RMS (solid) + peak (dim) + peak hold. */
class MeterView : public juce::Component
{
public:
    MeterView (juce::String titleText, bool scaleOnLeft) : title (std::move (titleText)), leftScale (scaleOnLeft) {}

    void setLevels (float rmsL, float rmsR, float peakL, float peakR)
    {
        const float rms[2] = { rmsL, rmsR }, pk[2] = { peakL, peakR };
        for (int c = 0; c < 2; ++c)
        {
            auto& ch = chans[(size_t) c];
            const float r = juce::jlimit (-90.0f, 6.0f, rms[c]);
            ch.rms = r > ch.rms ? ch.rms + (r - ch.rms) * 0.6f : ch.rms + (r - ch.rms) * 0.12f;
            const float p = juce::jlimit (-90.0f, 6.0f, pk[c]);
            ch.peak = p > ch.peak ? p : ch.peak - 0.8f;
            if (p > ch.hold) { ch.hold = p; ch.holdFrames = 45; }
            else if (--ch.holdFrames < 0) ch.hold = juce::jmax (-90.0f, ch.hold - 0.5f);
        }
        rmsText = juce::jmax (chans[0].rms, chans[1].rms);
        peakText = juce::jmax (chans[0].hold, chans[1].hold);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        theme::drawCard (g, getLocalBounds().toFloat());

        const float barX0 = leftScale ? 21.0f : 19.0f;
        const float barsCentre = barX0 + 10.0f;
        const float top = 32.0f, bottom = 390.0f;

        g.setFont (theme::caps (10.5f));
        g.setColour (theme::textDim);
        g.drawText (title, Rectangle<float> (barsCentre - 30.0f + 0.7f, 10.0f, 60.0f, 14.0f), Justification::centred, false);

        // scale on the outer side
        g.setFont (theme::regular (8.5f));
        g.setColour (theme::textFaint);
        for (int d : { 0, -6, -12, -18, -24, -36, -48 })
        {
            const float y = yFor ((float) d, top, bottom);
            auto r = leftScale ? Rectangle<float> (-3.0f, y - 6.0f, 20.0f, 12.0f)
                               : Rectangle<float> (43.0f, y - 6.0f, 20.0f, 12.0f);
            g.drawText (String (-d), r, leftScale ? Justification::centredRight : Justification::centredLeft, false);
        }

        ColourGradient grad (theme::accentB, 0.0f, bottom, theme::red, 0.0f, top, false);
        grad.addColour (0.55, theme::accentA);
        grad.addColour (0.80, Colour (0xff8fd99a));
        grad.addColour (0.92, theme::amber);

        for (int c = 0; c < 2; ++c)
        {
            const auto& ch = chans[(size_t) c];
            const float x = barX0 + c * 11.0f;
            auto bar = Rectangle<float> (x, top, 9.0f, bottom - top);
            g.setColour (theme::well);
            g.fillRoundedRectangle (bar, 2.0f);

            auto drawFill = [&] (float db, float alpha)
            {
                const float y = yFor (db, top, bottom);
                if (y >= bottom) return;
                g.setGradientFill (grad);
                g.setOpacity (alpha);
                g.fillRect (Rectangle<float> (x, y, 9.0f, bottom - y));
                g.setOpacity (1.0f);
            };
            drawFill (ch.peak, 0.5f);
            drawFill (ch.rms, 1.0f);

            // LED segmentation
            g.setColour (theme::well.withAlpha (0.9f));
            for (float y = bottom - 2.0f; y > top; y -= 3.0f)
                g.fillRect (x, y, 9.0f, 1.0f);

            if (ch.hold > -89.0f)
            {
                g.setColour (theme::text.withAlpha (0.95f));
                g.fillRect (x, yFor (ch.hold, top, bottom) - 1.0f, 9.0f, 2.0f);
            }
        }

        g.setFont (theme::regular (9.5f));
        g.setColour (theme::textDim);
        g.drawText ("P " + dbString (peakText), Rectangle<float> (barsCentre - 30.0f, 392.0f, 60.0f, 12.0f), Justification::centred, false);
        g.setFont (theme::bold (11.5f));
        g.setColour (theme::text);
        g.drawText (dbString (rmsText), Rectangle<float> (barsCentre - 30.0f, 404.0f, 60.0f, 14.0f), Justification::centred, false);
    }

private:
    static float yFor (float db, float top, float bottom)
    {
        const float n = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        return bottom - n * (bottom - top);
    }
    static juce::String dbString (float db)
    {
        return db <= -89.0f ? juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e")) : juce::String (db, 1);
    }

    struct Chan { float rms = -90.f, peak = -90.f, hold = -90.f; int holdFrames = 0; };
    std::array<Chan, 2> chans;
    juce::String title;
    bool leftScale;
    float rmsText = -90.f, peakText = -90.f;
};

//==============================================================================
/** History: LEVEL (input / output / target / threshold) or GAIN view. */
class HistoryView : public juce::Component
{
public:
    HistoryView()
    {
        inH.fill (-150.f); outH.fill (-150.f); gainH.fill (0.f);
        for (auto* b : { &levelBtn, &gainBtn })
        {
            b->setClickingTogglesState (false);
            addAndMakeVisible (b);
        }
        levelBtn.setButtonText ("LEVEL");
        gainBtn.setButtonText ("GAIN");
        levelBtn.onClick = [this] { gainView = false; updateButtons(); repaint(); };
        gainBtn.onClick  = [this] { gainView = true;  updateButtons(); repaint(); };
        updateButtons();
    }

    void setSpanish (bool spanish)
    {
        es = spanish;
        levelBtn.setButtonText (es ? "NIVEL" : "LEVEL");
        gainBtn.setButtonText (es ? "GANANCIA" : "GAIN");
        repaint();
    }

    void push (float in, float out, float gain, float tgt, float thr, bool thrManual)
    {
        inH[(size_t) pos] = in; outH[(size_t) pos] = out; gainH[(size_t) pos] = gain;
        pos = (pos + 1) % N;
        target = tgt; threshold = thr; showThr = thrManual;
        repaint();
    }

    void resized() override
    {
        levelBtn.setBounds (92, 8, 60, 22);
        gainBtn.setBounds (156, 8, 72, 22);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        theme::drawCard (g, getLocalBounds().toFloat());
        g.setFont (theme::caps (10.5f));
        g.setColour (theme::textDim);
        g.drawText (es ? "HISTORIAL" : "HISTORY", Rectangle<float> (14.0f, 12.0f, 80.0f, 14.0f), Justification::centredLeft, false);

        const Rectangle<float> plot (14.0f, 34.0f, 594.0f, 112.0f);
        drawLegend (g);

        g.setFont (theme::regular (9.0f));
        if (! gainView)
        {
            for (int d = 0; d >= -60; d -= 12)
                gridLine (g, plot, yLevel ((float) d, plot), String (d));

            // only the part of the history that has data (no flat line before it)
            int first = 0;
            while (first < N && inH[(size_t) ((pos + first) % N)] <= -140.0f && outH[(size_t) ((pos + first) % N)] <= -140.0f)
                ++first;
            Path inArea, inLine, outLine;
            const float x0 = plot.getX() + (float) first * plot.getWidth() / (float) (N - 1);
            inArea.startNewSubPath (x0, plot.getBottom());
            for (int i = first; i < N; ++i)
            {
                const int k = (pos + i) % N;
                const float x = plot.getX() + (float) i * plot.getWidth() / (float) (N - 1);
                const float yi = yLevel (inH[(size_t) k], plot), yo = yLevel (outH[(size_t) k], plot);
                inArea.lineTo (x, yi);
                if (i == first) { inLine.startNewSubPath (x, yi); outLine.startNewSubPath (x, yo); }
                else            { inLine.lineTo (x, yi); outLine.lineTo (x, yo); }
            }
            inArea.lineTo (plot.getRight(), plot.getBottom());
            inArea.closeSubPath();
            g.setGradientFill (ColourGradient (Colour (0x2e7c8696), 0.0f, plot.getY(), Colour (0x057c8696), 0.0f, plot.getBottom(), false));
            g.fillPath (inArea);
            g.setColour (Colour (0x8c7c8696));
            g.strokePath (inLine, PathStrokeType (1.2f));

            if (showThr)
            {
                const float y = yLevel (threshold, plot);
                const float dots[] = { 2.0f, 4.0f };
                g.setColour (theme::amber.withAlpha (0.9f));
                g.drawDashedLine (Line<float> (plot.getX(), y, plot.getRight(), y), dots, 2, 1.3f);
            }
            if (target > -100.0f)
            {
                const float y = yLevel (target, plot);
                const float dashes[] = { 7.0f, 4.0f };
                g.setColour (Colours::black.withAlpha (0.6f));
                g.drawLine (plot.getX(), y, plot.getRight(), y, 4.0f);
                g.setColour (Colours::white.withAlpha (0.95f));
                g.drawDashedLine (Line<float> (plot.getX(), y, plot.getRight(), y), dashes, 2, 1.6f);
            }

            ColourGradient og (theme::accentB, plot.getX(), 0.0f, theme::accentA, plot.getRight(), 0.0f, false);
            g.setGradientFill (og);
            g.setOpacity (0.15f);
            g.strokePath (outLine, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setOpacity (1.0f);
            g.setGradientFill (og);
            g.strokePath (outLine, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        else
        {
            for (int d : { 24, 12, 0, -12, -24 })
                gridLine (g, plot, yGain ((float) d, plot), (d > 0 ? "+" : "") + String (d));

            const float zero = yGain (0.0f, plot);
            int first = 0;
            while (first < N && inH[(size_t) ((pos + first) % N)] <= -140.0f) ++first;
            const float x0 = plot.getX() + (float) first * plot.getWidth() / (float) (N - 1);
            Path up, down, line;
            up.startNewSubPath (x0, zero);
            down.startNewSubPath (x0, zero);
            for (int i = first; i < N; ++i)
            {
                const int k = (pos + i) % N;
                const float x = plot.getX() + (float) i * plot.getWidth() / (float) (N - 1);
                const float gv = gainH[(size_t) k];
                up.lineTo (x, yGain (jmax (0.0f, gv), plot));
                down.lineTo (x, yGain (jmin (0.0f, gv), plot));
                if (i == first) line.startNewSubPath (x, yGain (gv, plot)); else line.lineTo (x, yGain (gv, plot));
            }
            up.lineTo (plot.getRight(), zero); up.closeSubPath();
            down.lineTo (plot.getRight(), zero); down.closeSubPath();
            g.setColour (Colours::white.withAlpha (0.55f));
            g.drawHorizontalLine ((int) zero, plot.getX(), plot.getRight());
            g.setColour (theme::accentA.withAlpha (0.28f)); g.fillPath (up);
            g.setColour (theme::amber.withAlpha (0.30f));   g.fillPath (down);
            g.setColour (theme::text);
            g.strokePath (line, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

private:
    void updateButtons()
    {
        levelBtn.setToggleState (! gainView, juce::dontSendNotification);
        gainBtn.setToggleState (gainView, juce::dontSendNotification);
    }

    void gridLine (juce::Graphics& g, juce::Rectangle<float> plot, float y, const juce::String& label)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (theme::textFaint);
        g.drawText (label, juce::Rectangle<float> (plot.getRight() + 4.0f, y - 6.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
    }

    void drawLegend (juce::Graphics& g)
    {
        using namespace juce;
        struct Item { String text; int kind; Colour c; };
        std::vector<Item> items;
        if (! gainView)
        {
            items = { { es ? "ENTRADA" : "INPUT", 0, Colour (0xb37c8696) }, { es ? "SALIDA" : "OUTPUT", 0, theme::accentA },
                      { es ? "OBJETIVO" : "TARGET", 1, Colours::white } };
            if (showThr) items.push_back ({ es ? "UMBRAL" : "THRESHOLD", 2, theme::amber });
        }
        else
            items = { { es ? "SUBE" : "BOOST", 3, theme::accentA }, { es ? "BAJA" : "CUT", 3, theme::amber },
                      { es ? "GANANCIA APLICADA" : "APPLIED GAIN", 0, theme::text } };

        const auto f = theme::caps (10.0f, 0.1f);
        g.setFont (f);
        float x = 638.0f;
        for (int i = (int) items.size() - 1; i >= 0; --i)
        {
            const auto& it = items[(size_t) i];
            const float tw = theme::textWidth (f, it.text);
            x -= tw;
            g.setColour (theme::textDim);
            g.drawText (it.text, Rectangle<float> (x, 12.0f, tw + 4.0f, 14.0f), Justification::centredLeft, false);
            x -= 20.0f;
            const float y = 19.0f;
            g.setColour (it.c);
            if (it.kind == 0)      g.fillRoundedRectangle (x, y - 1.5f, 14.0f, 3.0f, 1.5f);
            else if (it.kind == 3) { g.setOpacity (0.7f); g.fillRoundedRectangle (x, y - 4.0f, 14.0f, 8.0f, 2.0f); g.setOpacity (1.0f); }
            else
            {
                const float d1[] = { 3.0f, 2.0f }, d2[] = { 1.5f, 1.5f };
                g.drawDashedLine (Line<float> (x, y, x + 14.0f, y), it.kind == 1 ? d1 : d2, 2, 2.0f);
            }
            x -= 14.0f;
        }
    }

    static float yLevel (float db, juce::Rectangle<float> p)
    {
        const float n = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        return p.getBottom() - n * p.getHeight();
    }
    static float yGain (float g, juce::Rectangle<float> p)
    {
        return p.getCentreY() - juce::jlimit (-1.0f, 1.0f, g / 24.0f) * (p.getHeight() * 0.464f);
    }

    static constexpr int N = 300;    // 10 s at 30 Hz
    std::array<float, N> inH {}, outH {}, gainH {};
    int pos = 0;
    float target = -150.f, threshold = -50.f;
    bool showThr = false, gainView = false, es = false;
    PillButton levelBtn { theme::accentA, 9.0f }, gainBtn { theme::accentA, 9.0f };
};

//==============================================================================
/** Analyze button with progress fill. */
class AnalyzeButton : public juce::Button
{
public:
    AnalyzeButton() : juce::Button ("Analyze") {}

    void setSpanish (bool spanish) { if (es != spanish) { es = spanish; repaint(); } }

    void setState (bool analyzingNow, bool lockedNow, float progressNow)
    {
        if (analyzingNow != analyzing || lockedNow != locked || std::abs (progressNow - progress) > 0.004f)
        {
            analyzing = analyzingNow; locked = lockedNow; progress = progressNow;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        using namespace juce;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool enabled = isEnabled();
        g.setColour (theme::button);
        g.fillRoundedRectangle (r, 6.0f);

        String label (es ? "ANALIZAR" : "ANALYZE");
        Colour border = theme::accentA, txt = theme::accentA;
        if (! enabled)               { border = Colours::white.withAlpha (0.06f); txt = theme::textFaint; }
        else if (analyzing)
        {
            g.setColour (theme::accentA.withAlpha (0.33f));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.02f, 1.0f, progress)), 6.0f);
            label = String (es ? "ANALIZANDO " : "ANALYZING ") + String ((int) std::round (progress * 100.0f)) + "%";
            txt = theme::text;
        }
        else if (locked)
        {
            g.setGradientFill (ColourGradient (theme::accentB.withAlpha (0.32f), r.getX(), r.getY(),
                                               theme::accentB.withAlpha (0.10f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 6.0f);
            border = theme::accentB; txt = theme::accentB.brighter (0.3f);
            label = es ? "RE-ANALIZAR" : "RE-ANALYZE";
        }
        if (enabled && (over || down)) border = border.brighter (0.3f);
        g.setColour (border);
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        auto f = theme::caps (10.5f, 0.12f);
        for (float s = 10.5f; s > 7.0f && theme::textWidth (f, label) > (float) getWidth() - 12.0f; s -= 0.5f)
            f = theme::caps (s - 0.5f, 0.12f);
        g.setFont (f);
        g.setColour (txt);
        g.drawText (label, getLocalBounds(), Justification::centred, false);
    }

private:
    bool analyzing = false, locked = false, es = false;
    float progress = 0.0f;
};
