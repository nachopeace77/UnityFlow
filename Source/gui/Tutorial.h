#pragma once

// UnityFlow — first-run guided tour (Peace Audio Labs)
// Dims the window, lights up one control at a time and explains it in a bubble.
// Owned by the editor (no statics); it only hides itself, the editor keeps it.

#include <functional>
#include <vector>
#include "Theme.h"
#include "Widgets.h"

/** One translatable text: English and Spanish (UTF-8). */
struct Txt
{
    const char* en;
    const char* es;
    juce::String get (bool spanish) const { return juce::String (juce::CharPointer_UTF8 (spanish ? es : en)); }
};

class TutorialOverlay : public juce::Component
{
public:
    struct Step
    {
        juce::Rectangle<float> target;   // empty = centred welcome bubble
        Txt title, body;
    };

    TutorialOverlay()
    {
        for (auto* b : { &backBtn, &nextBtn, &skipBtn })
        {
            b->setClickingTogglesState (false);
            addAndMakeVisible (b);
        }
        nextBtn.setToggleState (true, juce::dontSendNotification);   // highlighted (mint)
        backBtn.onClick = [this] { if (index > 0) { --index; layout(); } };
        nextBtn.onClick = [this] { if (index + 1 < (int) steps.size()) { ++index; layout(); } else finish(); };
        skipBtn.onClick = [this] { finish(); };
        setWantsKeyboardFocus (true);
    }

    std::function<void()> onFinished;

    void start (std::vector<Step> s, bool spanish)
    {
        steps = std::move (s);
        es = spanish;
        index = 0;
        setVisible (true);
        toFront (true);
        layout();
    }

    void goTo (int step) { index = juce::jlimit (0, juce::jmax (0, (int) steps.size() - 1), step); layout(); }

    void setSpanish (bool spanish) { es = spanish; if (isVisible()) layout(); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey)     { finish(); return true; }
        if (k == juce::KeyPress::rightKey)      { nextBtn.triggerClick(); return true; }
        if (k == juce::KeyPress::leftKey)       { backBtn.triggerClick(); return true; }
        return false;
    }

    void mouseDown (const juce::MouseEvent&) override {}   // clicks never reach the plug-in underneath

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        if (steps.empty()) return;
        const auto& st = steps[(size_t) index];

        // dim everything except the control being explained
        Path dim;
        dim.addRectangle (getLocalBounds().toFloat());
        if (! st.target.isEmpty())
        {
            dim.addRoundedRectangle (st.target.expanded (5.0f), 10.0f);
            dim.setUsingNonZeroWinding (false);
        }
        g.setColour (Colours::black.withAlpha (0.72f));
        g.fillPath (dim);

        if (! st.target.isEmpty())
        {
            const auto ring = st.target.expanded (5.0f);
            g.setColour (theme::accentA.withAlpha (0.25f));
            g.drawRoundedRectangle (ring.expanded (3.0f), 12.0f, 5.0f);
            g.setGradientFill (ColourGradient (theme::accentB, ring.getX(), 0.0f, theme::accentA, ring.getRight(), 0.0f, false));
            g.drawRoundedRectangle (ring, 10.0f, 2.0f);
        }

        // bubble
        const auto b = bubble.toFloat();
        g.setColour (Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (b.translated (0.0f, 4.0f).expanded (2.0f), 12.0f);
        g.setGradientFill (ColourGradient (Colour (0xff1a2029), b.getX(), b.getY(), Colour (0xff0d1016), b.getX(), b.getBottom(), false));
        g.fillRoundedRectangle (b, 12.0f);
        g.setGradientFill (ColourGradient (theme::accentB, b.getX(), 0.0f, theme::accentA, b.getRight(), 0.0f, false));
        g.drawRoundedRectangle (b.reduced (0.5f), 12.0f, 1.2f);

        auto inner = bubble.reduced (18, 14);
        g.setFont (theme::caps (9.0f, 0.2f));
        g.setColour (theme::textDim);
        g.drawText (String (index + 1) + " / " + String ((int) steps.size()), inner.removeFromTop (14), Justification::centredLeft, false);
        g.setFont (theme::bold (16.0f, 0.02f));
        g.setColour (theme::text);
        g.drawText (st.title.get (es), inner.removeFromTop (24), Justification::centredLeft, true);
        inner.removeFromTop (4);
        bodyLayout.draw (g, inner.removeFromTop ((int) std::ceil (bodyLayout.getHeight()) + 2).toFloat());
    }

private:
    void layout()
    {
        using namespace juce;
        if (steps.empty()) return;
        const auto& st = steps[(size_t) index];
        const int w = 330;

        AttributedString as;
        as.setJustification (Justification::topLeft);
        as.append (st.body.get (es), theme::regular (12.5f), theme::textMid);
        as.setLineSpacing (2.0f);
        bodyLayout.createLayout (as, (float) (w - 36));
        const int h = 14 + 14 + 24 + 4 + (int) std::ceil (bodyLayout.getHeight()) + 14 + 30 + 14;

        const auto area = getLocalBounds().reduced (12);
        Rectangle<int> r (w, h);
        if (st.target.isEmpty())
            r = r.withCentre (area.getCentre());
        else
        {
            const auto t = st.target.expanded (12.0f).toNearestInt();
            if (t.getBottom() + h <= area.getBottom())      r.setPosition (t.getCentreX() - w / 2, t.getBottom());
            else if (t.getY() - h >= area.getY())           r.setPosition (t.getCentreX() - w / 2, t.getY() - h);
            else if (t.getRight() + w <= area.getRight())   r.setPosition (t.getRight(), t.getCentreY() - h / 2);
            else                                            r.setPosition (t.getX() - w, t.getCentreY() - h / 2);
            r = r.constrainedWithin (area);
        }
        bubble = r;

        const bool last = index + 1 == (int) steps.size();
        backBtn.setButtonText (es ? juce::String (juce::CharPointer_UTF8 ("ATR\xc3\x81S")) : juce::String ("BACK"));
        nextBtn.setButtonText (last ? (es ? "LISTO" : "DONE") : (es ? "SIGUIENTE" : "NEXT"));
        skipBtn.setButtonText (es ? "SALTAR" : "SKIP");
        auto row = bubble.reduced (18, 14).removeFromBottom (28);
        nextBtn.setBounds (row.removeFromRight (92));
        row.removeFromRight (8);
        backBtn.setBounds (row.removeFromRight (74));
        backBtn.setVisible (index > 0);
        skipBtn.setBounds (row.removeFromLeft (70));
        skipBtn.setVisible (! last);
        repaint();
        grabKeyboardFocus();
    }

    void finish()
    {
        setVisible (false);
        if (onFinished) onFinished();
    }

    std::vector<Step> steps;
    int index = 0;
    bool es = false;
    juce::Rectangle<int> bubble;
    juce::TextLayout bodyLayout;
    PillButton backBtn { theme::accentB, 9.5f }, nextBtn { theme::accentA, 9.5f }, skipBtn { theme::textDim, 9.5f };
};
