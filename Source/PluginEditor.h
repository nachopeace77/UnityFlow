#pragma once
#include <array>

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "gui/Theme.h"
#include "gui/Widgets.h"
#include "gui/Tutorial.h"
#include "gui/UpdateChecker.h"

class UnityLookAndFeel : public juce::LookAndFeel_V4
{
public:
    UnityLookAndFeel()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff0d1117));
        setColour (juce::PopupMenu::textColourId, juce::Colour (0xffc9d1dc));
        setColour (juce::PopupMenu::headerTextColourId, theme::textDim);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::accentA.withAlpha (0.18f));
        setColour (juce::PopupMenu::highlightedTextColourId, theme::text);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff0d1117));
        setColour (juce::TooltipWindow::textColourId, theme::text);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colours::white.withAlpha (0.12f));
    }

    juce::Font getPopupMenuFont() override { return theme::medium (12.0f); }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRect (0, 0, width, height, 1);
    }

    void drawPopupMenuSectionHeaderWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area,
                                                const juce::String& sectionName, const juce::PopupMenu::Options&) override
    {
        g.setFont (theme::caps (8.5f, 0.2f));
        g.setColour (theme::textDim);
        g.drawText (sectionName, area.reduced (12, 0).withTrimmedTop (4), juce::Justification::centredLeft, false);
    }
};

class UnityFlowEditor : public juce::AudioProcessorEditor,
                        private juce::Timer
{
public:
    explicit UnityFlowEditor (UnityFlowProcessor&);
    ~UnityFlowEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Language of the interface (saved for every instance on this computer). */
    void setSpanish (bool spanish, bool save = true);
    /** Snapshot / test hook: -1 hides the tour without marking it as seen. */
    void showTutorialStep (int step);
    /** Snapshot hook: shows the "new version" notice without going online. */
    void showUpdateNoticeForSnapshot (const juce::String& version)
    {
        updates::Info i; i.ok = true; i.newer = true; i.latest = version;
        applyUpdateInfo (i, true);
    }

private:
    juce::String tr (const char* en, const char* es) const { return juce::String (juce::CharPointer_UTF8 (spanish ? es : en)); }
    void applyLanguage();
    void showSettingsMenu();
    void startTutorial();
    std::vector<TutorialOverlay::Step> tutorialSteps() const;
    void startUpdateCheck (bool userRequested);
    void applyUpdateInfo (const updates::Info& info, bool fromCache);
    juce::String updateStatusText() const;
    void timerCallback() override;
    void paintPanel (juce::Graphics&);
    void paintPanelOver (juce::Graphics&);
    void showPresetMenu();
    int currentPreset() const;

    struct Panel : public juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint, onPaintOver;
        void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
        void paintOverChildren (juce::Graphics& g) override { if (onPaintOver) onPaintOver (g); }
    };

    UnityFlowProcessor& proc;

    // Order matters: fonts outlive the LookAndFeel, which outlives the components.
    juce::SharedResourcePointer<theme::Fonts> fonts;
    UnityLookAndFeel lnf;
    Panel panel;

    PresetButton presetButton;
    BypassButton bypassButton;
    HistoryView history;
    MeterView meterIn { "IN", true }, meterOut { "OUT", false };
    AutoKnob targetKnob, thresholdKnob;
    PillButton targetPill { theme::accentA }, thresholdPill { theme::amber };
    AnalyzeButton analyzeButton;
    juce::TextButton gainTitleHit;
    GearButton gearButton;
    TutorialOverlay tutorial;

    // per-computer settings (language, tour seen). Owned here, never static.
    std::unique_ptr<juce::PropertiesFile> settings;
    bool spanish = false;
    juce::TooltipWindow tooltips { this, 700 };
    juce::TextButton updateHit;                 // invisible click area over the footer notice

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, targetAutoAtt, thrAutoAtt;

    // live values (message thread)
    int dispMode = 0;
    float gainDb = 0.f, inRms = -150.f, outRms = -150.f, outPeakHold = -150.f;
    float outPeakDisplay = -150.f;  // eased copy of outPeakHold shown in the PICO cell (never used for audio)
    float dynDisplay = 0.f;         // eased copy of the DIN (peak - rms) cell
    // RMS / DIN cells: averaged in POWER over a fixed window (like a normal meter), not as an
    // eased dB number -- see the timer in PluginEditor.cpp. 30 frames = 1 s at the 30 Hz refresh.
    std::array<float, 90> meterPow {}, meterPk {};
    int meterPos = 0, meterFill = 0;
    float rmsShown = -150.f;
    int outPeakFrames = 0;
    float targetDb = -150.f, thresholdDb = -50.f, noiseDb = -150.f, refDb = -150.f, deltaDb = 0.f, progress = 0.f;
    bool analyzing = false, locked = false, hasRef = false, bypassed = false, targetAuto = true, thrAuto = true;
    float pulse = 0.f;

    // update notice
    enum class UpdState { idle, off, checking, failed, upToDate, available };
    UpdState updState = UpdState::idle;
    updates::Info updInfo;
    int ticksOpen = 0;
    bool updCheckStarted = false;
    updates::Checker updateChecker;   // last member: its thread stops first when the editor closes

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnityFlowEditor)
};
