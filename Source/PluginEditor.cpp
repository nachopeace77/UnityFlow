#include "PluginEditor.h"

using namespace juce;

namespace
{
    // Card rectangles of the design (820 x 528)
    const Rectangle<float> rGain   { 84.f, 230.f, 206.f, 166.f };
    const Rectangle<float> rTarget { 298.f, 230.f, 224.f, 258.f };
    const Rectangle<float> rOutput { 530.f, 230.f, 206.f, 166.f };
    const Rectangle<float> rThresh { 84.f, 404.f, 206.f, 84.f };
    const Rectangle<float> rAnalyze{ 530.f, 404.f, 206.f, 84.f };
    const Rectangle<int>   rHeader { 0, 0, 820, 57 };

    float linToDb (float v) { return v > 1.0e-7f ? 20.0f * std::log10 (v) : -150.0f; }
}

UnityFlowEditor::UnityFlowEditor (UnityFlowProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      targetKnob (*p.apvts.getParameter (ParamIDs::target), *p.apvts.getParameter (ParamIDs::targetAuto), -42.0f, -6.0f),
      thresholdKnob (*p.apvts.getParameter (ParamIDs::threshold), *p.apvts.getParameter (ParamIDs::thrAuto), -80.0f, -20.0f)
{
    setOpaque (true);
    panel.setLookAndFeel (&lnf);
    panel.onPaint = [this] (Graphics& g) { paintPanel (g); };
    panel.onPaintOver = [this] (Graphics& g) { paintPanelOver (g); };
    setLookAndFeel (&lnf);
    addAndMakeVisible (panel);

    for (auto* c : std::initializer_list<Component*> { &presetButton, &bypassButton, &history, &meterIn, &meterOut,
                                                       &targetKnob, &thresholdKnob, &targetPill, &thresholdPill,
                                                       &analyzeButton, &gainTitleHit, &gearButton, &updateHit })
        panel.addAndMakeVisible (c);
    addChildComponent (tutorial);              // above the panel and everything it paints

    presetButton.setBounds (306, 13, 150, 30);
    bypassButton.setBounds (464, 13, 30, 30);
    history.setBounds (84, 64, 652, 158);
    meterIn.setBounds (16, 64, 60, 424);
    meterOut.setBounds (744, 64, 60, 424);
    targetKnob.setBounds (330, 272, 160, 160);
    targetPill.setBounds (382, 454, 56, 22);
    thresholdKnob.setBounds (102, 420, 52, 52);
    thresholdPill.setBounds (234, 434, 46, 20);
    analyzeButton.setBounds (542, 422, 110, 48);
    gainTitleHit.setBounds (96, 240, 182, 22);
    gearButton.setBounds (626, 500, 24, 24);
    updateHit.setBounds (150, 498, 468, 28);
    tutorial.setBounds (0, 0, theme::baseWidth, theme::baseHeight);

    gainTitleHit.setAlpha (0.0f);
    gainTitleHit.setMouseCursor (MouseCursor::PointingHandCursor);
    gainTitleHit.onClick = [this] { dispMode = (dispMode + 1) % 3; panel.repaint (rGain.toNearestInt()); };

    presetButton.onClick = [this] { showPresetMenu(); };
    gearButton.onClick = [this] { showSettingsMenu(); };
    gearButton.setMouseCursor (MouseCursor::PointingHandCursor);
    updateHit.setAlpha (0.0f);
    updateHit.setVisible (false);
    updateHit.setMouseCursor (MouseCursor::PointingHandCursor);
    updateHit.onClick = [this] { URL (updInfo.url.isNotEmpty() ? updInfo.url : String (updates::releasesPage)).launchInDefaultBrowser(); };

    targetPill.setClickingTogglesState (true);
    thresholdPill.setClickingTogglesState (true);

    // settings: language and "tour already seen", shared by every instance on this computer
    {
        PropertiesFile::Options o;
        o.applicationName = "UnityFlow";
        o.folderName = "Peace Audio Labs";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 0;          // write at once: no background timer
        settings = std::make_unique<PropertiesFile> (o);
    }
    const String lang = settings->getValue ("language");
    spanish = lang.isNotEmpty() ? lang == "es" : SystemStats::getUserLanguage().startsWithIgnoreCase ("es");
    tutorial.onFinished = [this]
    {
        if (settings != nullptr) settings->setValue ("tutorialSeen", true);
    };
    applyLanguage();

    bypassAtt     = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::bypass, bypassButton);
    targetAutoAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::targetAuto, targetPill);
    thrAutoAtt    = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, ParamIDs::thrAuto, thresholdPill);

    auto& r = proc.readings();
    targetKnob.autoValue = [&r] { return r.hasReference.load() ? r.referenceDb.load() : -42.0f; };
    thresholdKnob.autoValue = [&r] { return r.thresholdDb.load(); };

    analyzeButton.onClick = [this]
    {
        if (proc.readings().analyzing.load()) proc.cancelAnalyze();
        else                                  proc.requestAnalyze();
    };

    setResizable (true, true);
    setResizeLimits (theme::baseWidth * 3 / 4, theme::baseHeight * 3 / 4, theme::baseWidth * 2, theme::baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) theme::baseWidth / (double) theme::baseHeight);
    setSize (theme::baseWidth, theme::baseHeight);

    timerCallback();
    startTimerHz (30);

    if (! settings->getBoolValue ("tutorialSeen", false))
        startTutorial();                          // first time on this computer
}

UnityFlowEditor::~UnityFlowEditor()
{
    stopTimer();
    updateChecker.stop();                         // background check ends before anything else goes
    PopupMenu::dismissAllActiveMenus();
    tutorial.onFinished = nullptr;
    if (settings != nullptr) settings->saveIfNeeded();
    bypassAtt.reset();
    targetAutoAtt.reset();
    thrAutoAtt.reset();
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void UnityFlowEditor::paint (Graphics& g)
{
    g.fillAll (theme::bgBottom);
}

void UnityFlowEditor::resized()
{
    const float scale = jmin ((float) getWidth() / (float) theme::baseWidth, (float) getHeight() / (float) theme::baseHeight);
    panel.setBounds (0, 0, theme::baseWidth, theme::baseHeight);
    panel.setTransform (AffineTransform::scale (scale));
    tutorial.setTransform (AffineTransform::scale (scale));
}

int UnityFlowEditor::currentPreset() const
{
    return jlimit (0, kNumPresets - 1, (int) std::lround (proc.apvts.getRawParameterValue (ParamIDs::preset)->load()));
}

void UnityFlowEditor::showPresetMenu()
{
    PopupMenu menu;
    const int current = currentPreset();
    const char* group = nullptr;
    for (int i = 0; i < kNumPresets; ++i)
    {
        const auto& pr = kPresets[i];
        if (pr.group != nullptr && (group == nullptr || String (group) != pr.group))
        {
            group = pr.group;
            menu.addSectionHeader (tr (pr.group, pr.groupEs));
        }
        menu.addItem (i + 1, tr (pr.name, pr.nameEs), true, i == current);
    }

    presetButton.open = true;
    presetButton.repaint();

    SafePointer<UnityFlowEditor> safe (this);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (232),
                        [safe] (int result)
                        {
                            if (safe == nullptr) return;
                            safe->presetButton.open = false;
                            safe->presetButton.repaint();
                            if (result <= 0) return;
                            if (auto* param = safe->proc.apvts.getParameter (ParamIDs::preset))
                            {
                                param->beginChangeGesture();
                                param->setValueNotifyingHost (param->convertTo0to1 ((float) (result - 1)));
                                param->endChangeGesture();
                            }
                        });
}

void UnityFlowEditor::timerCallback()
{
    auto& r = proc.readings();
    auto& s = proc.apvts;

    bypassed   = s.getRawParameterValue (ParamIDs::bypass)->load() > 0.5f;
    targetAuto = s.getRawParameterValue (ParamIDs::targetAuto)->load() > 0.5f;
    thrAuto    = s.getRawParameterValue (ParamIDs::thrAuto)->load() > 0.5f;

    gainDb     = r.gainDb.load();
    // The engine already averages RMS over 300 ms, but at a 30 Hz UI refresh the
    // digits still change every frame -- too fast to actually read. Ease the
    // numbers shown on screen with their own ~1.6 s time constant (doubled again
    // after the first pass still felt too fast to read); this touches only the
    // display (inRms/outRms here), never the audio or the gain engine.
    const float displayA = 1.0f - std::exp (-(1.0f / 30.0f) / 1.6f);
    const float inRmsRaw  = r.inRmsStereoDb.load();
    const float outRmsRaw = r.outRmsStereoDb.load();
    inRms  += displayA * (inRmsRaw  - inRms);
    outRms += displayA * (outRmsRaw - outRms);
    targetDb   = targetAuto ? r.targetDb.load() : s.getRawParameterValue (ParamIDs::target)->load();
    thresholdDb= thrAuto ? r.thresholdDb.load() : s.getRawParameterValue (ParamIDs::threshold)->load();
    noiseDb    = r.noiseFloorDb.load();
    refDb      = r.referenceDb.load();
    hasRef     = r.hasReference.load();
    deltaDb    = r.deltaDb.load();
    analyzing  = r.analyzing.load();
    locked     = r.referenceLocked.load();
    progress   = r.progress.load();

    const float inPk[2]  = { linToDb (r.inPeak[0].exchange (0.0f)),  linToDb (r.inPeak[1].exchange (0.0f)) };
    const float outPk[2] = { linToDb (r.outPeak[0].exchange (0.0f)), linToDb (r.outPeak[1].exchange (0.0f)) };
    meterIn.setLevels (r.inRmsDb[0].load(), r.inRmsDb[1].load(), inPk[0], inPk[1]);
    meterOut.setLevels (r.outRmsDb[0].load(), r.outRmsDb[1].load(), outPk[0], outPk[1]);

    // PICO: hold the loudest peak for ~5 s, then ease it down slowly (~1.8 dB/s)
    // -- the previous 3 s hold / 4.5 dB/s drop still read as "too fast" in testing.
    const float outPkNow = jmax (outPk[0], outPk[1]);
    if (outPkNow > outPeakHold) { outPeakHold = outPkNow; outPeakFrames = 150; }
    else if (--outPeakFrames < 0) outPeakHold = jmax (-150.0f, outPeakHold - 0.06f);
    // The hold value above still *jumps* to a new peak instantly (that's correct
    // peak-detection), which is what made the PICO cell feel like it was flickering.
    // Ease only the displayed digits toward it (~150 ms time constant -- fast enough
    // to still catch real peaks, slow enough that the number doesn't appear to snap).
    const float peakDisplayA = 1.0f - std::exp (-(1.0f / 30.0f) / 0.15f);
    outPeakDisplay += peakDisplayA * (outPeakHold - outPeakDisplay);

    // RMS and DIN cells, measured the way a normal meter does. They used to be eased dB
    // numbers: averaging decibels reads low on anything with attacks, every pause dragged
    // the RMS cell down toward -100 dB or lower, and DIN (= a peak held for 5 s minus that
    // collapsing RMS) showed impossible values like 50-70 dB. Now:
    //  * RMS  = the engine's 300 ms AES17 RMS, averaged in POWER over the last 1.5 s
    //           (steady enough to read, still the true RMS of what just played);
    //  * DIN  = loudest sample peak minus the power-averaged RMS over the same last 3 s,
    //           i.e. the real crest factor of the music; it is only updated while something
    //           is actually playing, so pauses don't turn it into nonsense.
    meterPow[(size_t) meterPos] = outRmsRaw > -140.0f ? std::pow (10.0f, outRmsRaw / 10.0f) : 0.0f;
    meterPk[(size_t) meterPos]  = outPkNow;
    meterPos = (meterPos + 1) % (int) meterPow.size();
    meterFill = jmin (meterFill + 1, (int) meterPow.size());
    auto windowPow = [this] (int frames)
    {
        frames = jmin (frames, meterFill);
        double sum = 0.0;
        for (int k = 1; k <= frames; ++k)
            sum += meterPow[(size_t) ((meterPos - k + (int) meterPow.size()) % (int) meterPow.size())];
        return frames > 0 ? sum / frames : 0.0;
    };
    const double p15 = windowPow (45), p3 = windowPow (90);
    rmsShown = p15 > 1.0e-15 ? (float) (10.0 * std::log10 (p15)) : -150.0f;
    float pk3 = -150.0f;
    for (int k = 1; k <= meterFill; ++k)
        pk3 = jmax (pk3, meterPk[(size_t) ((meterPos - k + (int) meterPk.size()) % (int) meterPk.size())]);
    const float rms3 = p3 > 1.0e-15 ? (float) (10.0 * std::log10 (p3)) : -150.0f;
    if (rms3 > -70.0f && pk3 > -140.0f)
    {
        const float dynDisplayA = 1.0f - std::exp (-(1.0f / 30.0f) / 0.5f);
        dynDisplay += dynDisplayA * (jmax (0.0f, pk3 - rms3) - dynDisplay);
    }

    history.push (inRms, outRms, bypassed ? 0.0f : gainDb, (targetAuto && ! hasRef) ? -150.0f : targetDb, thresholdDb, ! thrAuto);

    targetKnob.refresh();
    thresholdKnob.refresh();
    targetPill.setButtonText (targetAuto ? "AUTO" : "MANUAL");
    thresholdPill.setButtonText (thrAuto ? "AUTO" : "MANUAL");
    analyzeButton.setEnabled (targetAuto);
    analyzeButton.setState (analyzing, locked, progress);
    presetButton.setPresetName (tr (kPresets[currentPreset()].name, kPresets[currentPreset()].nameEs));

    // the online check starts 2 s after the window opens (a quick open/close never touches the network)
    if (! updCheckStarted && ++ticksOpen > 60)
    {
        updCheckStarted = true;
       #if ! UF_SNAPSHOT
        startUpdateCheck (false);
       #endif
    }

    pulse += 0.18f;
    if (pulse > MathConstants<float>::twoPi) pulse -= MathConstants<float>::twoPi;

    panel.repaint (rHeader);
    panel.repaint (rGain.toNearestInt());
    panel.repaint (rTarget.toNearestInt());
    panel.repaint (rOutput.toNearestInt());
    panel.repaint (rThresh.toNearestInt());
    panel.repaint (rAnalyze.toNearestInt());
    if (updState == UpdState::available)
        panel.repaint (150, 496, 470, 32);
}

void UnityFlowEditor::paintPanel (Graphics& g)
{
    const auto W = (float) theme::baseWidth, H = (float) theme::baseHeight;

    // ---------------------------------------------------------------- background
    g.setGradientFill (ColourGradient (theme::bgTop, 0.0f, 0.0f, theme::bgBottom, 0.0f, H, false));
    g.fillAll();
    g.setGradientFill (ColourGradient (theme::accentA.withAlpha (0.07f), 410.0f, 300.0f, Colours::transparentBlack, 830.0f, 300.0f, true));
    g.fillAll();

    // ---------------------------------------------------------------- header
    {
        Path wave;
        for (int i = 0; i <= 60; ++i)
        {
            const float t = (float) i / 60.0f, amp = (1.0f - t) * (1.0f - t) * 11.5f;
            const float x = 20.0f + t * 34.0f, y = 28.0f + amp * std::sin (t * MathConstants<float>::pi * 5.0f);
            if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
        }
        g.setGradientFill (ColourGradient (theme::accentB, 20.0f, 0.0f, theme::accentA, 54.0f, 0.0f, false));
        g.strokePath (wave, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded));

        const auto fUnity = theme::bold (24.0f, 0.1f), fFlow = theme::regular (24.0f, 0.1f);
        g.setFont (fUnity);
        g.setColour (theme::text);
        g.drawText ("UNITY", Rectangle<float> (66.0f, 4.0f, 120.0f, 32.0f), Justification::centredLeft, false);
        const float uw = theme::textWidth (fUnity, "UNITY") - 1.0f;
        g.setFont (fFlow);
        g.setColour (theme::accentA);
        g.drawText ("FLOW", Rectangle<float> (66.0f + uw, 4.0f, 120.0f, 32.0f), Justification::centredLeft, false);

        g.setFont (theme::caps (8.5f, 0.3f));
        g.setColour (theme::textDim);
        g.drawText ("PROFESSIONAL AUTO GAIN STAGING", Rectangle<float> (67.0f, 35.0f, 240.0f, 12.0f), Justification::centredLeft, false);

        // status
        String status; Colour sc;
        if (bypassed)              { status = tr ("BYPASSED", "EN BYPASS"); sc = theme::red; }
        else if (! targetAuto)     { status = tr ("MANUAL TARGET", "OBJETIVO MANUAL"); sc = theme::accentB; }
        else if (analyzing)        { status = tr ("LEARNING ", "APRENDIENDO ") + String ((int) std::round (progress * 100.0f)) + "%"; sc = theme::accentA; }
        else if (locked)           { status = tr ("UNITY \xc2\xb7 LOCKED", "UNITY \xc2\xb7 FIJADO"); sc = theme::accentB; }
        else                       { status = String (CharPointer_UTF8 ("UNITY \xc2\xb7 AUTO")); sc = theme::accentA; }
        const auto fs = theme::caps (10.5f, 0.14f);
        g.setFont (fs);
        g.setColour (sc);
        g.drawText (status, Rectangle<float> (500.0f, 20.0f, 150.0f, 16.0f), Justification::centredRight, false);
        const float sw = theme::textWidth (fs, status);
        const Point<float> led (650.0f - sw - 14.0f, 28.0f);
        g.setColour (sc.withAlpha (0.25f + 0.25f * (0.5f + 0.5f * std::sin (pulse))));
        g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (led));
        g.setColour (sc);
        g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (led));

        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRect (666.0f, 14.0f, 1.0f, 28.0f);

        // signature
        g.setFont (theme::caps (7.5f, 0.34f));
        g.setColour (theme::textDim);
        g.drawText ("DESIGNED BY", Rectangle<float> (680.0f, 8.0f, 118.0f, 10.0f), Justification::centredRight, false);
        const auto fSig = theme::script (24.0f);
        g.setGradientFill ([] {
            ColourGradient cg (Colours::white, 712.0f, 0.0f, theme::accentB, 800.0f, 0.0f, false);
            cg.addColour (0.35, Colour (0xffd6fbf3));
            cg.addColour (0.72, theme::accentA);
            return cg; }());
        g.setFont (fSig);
        g.drawText ("Nacho Peace", Rectangle<float> (660.0f, 15.0f, 139.0f, 32.0f), Justification::centredRight, false);
        Path swash;
        swash.startNewSubPath (712.0f, 46.0f);
        swash.cubicTo (738.0f, 43.5f, 764.0f, 48.0f, 801.0f, 44.0f);
        g.setGradientFill (ColourGradient (theme::accentA.withAlpha (0.0f), 712.0f, 0.0f, theme::accentB.withAlpha (0.75f), 801.0f, 0.0f, false));
        g.strokePath (swash, PathStrokeType (1.1f, PathStrokeType::curved, PathStrokeType::rounded));

        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRect (16.0f, 56.0f, W - 32.0f, 1.0f);
    }

    // ---------------------------------------------------------------- cards
    for (auto r : { rGain, rTarget, rOutput, rThresh, rAnalyze })
        theme::drawCard (g, r);

    // ---- applied gain / input / output
    {
        const String titles[] = { tr ("APPLIED GAIN", "GANANCIA APLICADA"), tr ("INPUT LOUDNESS", "VOLUMEN DE ENTRADA"),
                                  tr ("OUTPUT LOUDNESS", "VOLUMEN DE SALIDA") };
        g.setFont (theme::caps (11.0f));
        g.setColour (theme::textDim);
        g.drawText (titles[dispMode] + String (CharPointer_UTF8 ("  \xe2\x80\xba")),
                    Rectangle<float> (96.0f, 240.0f, 182.0f, 22.0f), Justification::centred, false);

        const float shownGain = bypassed ? 0.0f : gainDb;
        String num, label; Colour lc = shownGain >= 0.0f ? theme::accentA : theme::amber;
        if (dispMode == 0) { num = theme::signed1 (shownGain); label = shownGain >= -0.05f ? tr ("dB  BOOST", "dB  SUBE") : tr ("dB  CUT", "dB  BAJA"); }
        else
        {
            const float v = dispMode == 1 ? inRms : outRms;
            num = v <= -140.0f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : theme::fmt1 (v);
            label = "dBFS RMS"; lc = theme::textDim;
        }
        g.setFont (theme::bold (40.0f));
        g.setColour (bypassed ? theme::textDim : theme::text);
        g.drawText (num, Rectangle<float> (96.0f, 264.0f, 182.0f, 50.0f), Justification::centred, false);
        g.setFont (theme::caps (11.0f));
        g.setColour (lc);
        g.drawText (label, Rectangle<float> (96.0f, 320.0f, 182.0f, 16.0f), Justification::centred, false);

        const Rectangle<float> bar (108.0f, 355.0f, 158.0f, 8.0f);
        g.setColour (theme::well);
        g.fillRoundedRectangle (bar, 4.0f);
        const float cx = bar.getCentreX();
        const float x2 = cx + jlimit (-1.0f, 1.0f, shownGain / 24.0f) * bar.getWidth() * 0.5f;
        auto fill = Rectangle<float> (jmin (cx, x2), bar.getY(), std::abs (x2 - cx), bar.getHeight());
        const Colour bc = shownGain >= 0.0f ? theme::accentA : theme::amber;
        g.setColour (bc.withAlpha (0.25f));
        g.fillRoundedRectangle (fill.expanded (0.0f, 3.0f), 4.0f);
        g.setColour (bc);
        g.fillRoundedRectangle (fill, 4.0f);
        g.setColour (Colours::white.withAlpha (0.6f));
        g.fillRect (cx - 0.5f, 351.0f, 1.0f, 16.0f);
        g.setFont (theme::regular (9.0f));
        g.setColour (theme::textFaint);
        const Rectangle<float> lab (108.0f, 369.0f, 158.0f, 12.0f);
        g.drawText ("-24", lab, Justification::centredLeft, false);
        g.drawText ("0", lab, Justification::centred, false);
        g.drawText ("+24", lab, Justification::centredRight, false);
    }

    // ---- target
    {
        g.setFont (theme::caps (11.0f));
        g.setColour (theme::textDim);
        g.drawText (tr ("TARGET LEVEL", "NIVEL OBJETIVO"), Rectangle<float> (306.0f, 240.0f, 208.0f, 14.0f), Justification::centred, false);
    }

    // ---- output
    {
        g.setFont (theme::caps (10.5f));
        g.setColour (theme::textDim);
        g.drawText (tr ("OUTPUT", "SALIDA"), Rectangle<float> (542.0f, 240.0f, 80.0f, 14.0f), Justification::centredLeft, false);

        const String delta = (targetAuto && ! bypassed) ? theme::signed1 (deltaDb) + " dB" : String (CharPointer_UTF8 ("\xe2\x80\x94"));
        const auto fv = theme::bold (10.0f), fl = theme::regular (10.0f);
        const float dw = theme::textWidth (fv, delta);
        g.setFont (fv);
        g.setColour (theme::text);
        g.drawText (delta, Rectangle<float> (724.0f - dw - 2.0f, 240.0f, dw + 4.0f, 14.0f), Justification::centredRight, false);
        g.setFont (fl);
        g.setColour (theme::textMid);
        g.drawText (tr ("\xce\x94 vs input", "\xce\x94 vs entrada"), Rectangle<float> (600.0f, 240.0f, 124.0f - dw - 6.0f, 14.0f), Justification::centredRight, false);

        const float pk = outPeakDisplay, rms = rmsShown;
        const float dyn = dynDisplay;
        struct Cell { String label; String value; Colour c; const char* unit; };
        auto dbv = [] (float v) { return v <= -140.0f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : theme::fmt1 (v); };
        const Cell cells[3] = { { tr ("PEAK", "PICO"), dbv (pk), theme::text, "dBFS" },
                                { "RMS", dbv (rms), theme::accentA, "dBFS" },
                                { tr ("DYN", "DIN"), theme::fmt1 (dyn), theme::text, "dB" } };
        const float cw = (182.0f - 10.0f) / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            const Rectangle<float> c (542.0f + i * (cw + 5.0f), 262.0f, cw, 120.0f);
            g.setColour (theme::button);
            g.fillRoundedRectangle (c, 8.0f);
            g.setColour (Colours::white.withAlpha (0.09f));
            g.drawRoundedRectangle (c.reduced (0.5f), 8.0f, 1.0f);
            g.setFont (theme::caps (9.5f));
            g.setColour (theme::textDim);
            g.drawText (cells[i].label, Rectangle<float> (c.getX(), 296.0f, cw, 13.0f), Justification::centred, false);
            g.setFont (theme::bold (18.0f));
            g.setColour (cells[i].c);
            g.drawText (cells[i].value, Rectangle<float> (c.getX(), 311.0f, cw, 24.0f), Justification::centred, false);
            g.setFont (theme::regular (9.0f));
            g.setColour (theme::textDim);
            g.drawText (cells[i].unit, Rectangle<float> (c.getX(), 337.0f, cw, 12.0f), Justification::centred, false);
        }
    }

    // ---- threshold
    {
        g.setFont (theme::caps (10.5f));
        g.setColour (theme::textDim);
        g.drawText (tr ("THRESHOLD", "UMBRAL"), Rectangle<float> (158.0f, 416.0f, 90.0f, 14.0f), Justification::centredLeft, false);
        g.setFont (theme::bold (14.0f));
        g.setColour (theme::amber);
        g.drawText (theme::fmt1 (thresholdDb) + " dB", Rectangle<float> (158.0f, 433.0f, 76.0f, 18.0f), Justification::centredLeft, false);
        g.setFont (theme::regular (9.5f));
        g.setColour (theme::textMid);
        const String sub = thrAuto ? ((noiseDb > -140.0f && noiseDb < thresholdDb - 3.0f) ? tr ("Noise floor ", "Ruido de fondo ") + theme::fmt1 (noiseDb) + " dB"
                                                                                        : tr ("Ignores audio below this", "Ignora el audio por debajo"))
                                   : tr ("Double-click knob for AUTO", "Doble clic en la perilla: AUTO");
        g.drawText (sub, Rectangle<float> (158.0f, 454.0f, 128.0f, 13.0f), Justification::centredLeft, true);
    }

    // ---- analyze / reference
    {
        String title, value;
        if (! targetAuto)      { title = "MANUAL"; value = tr ("Fixed target", "Objetivo fijo"); }
        else if (analyzing)    { title = tr ("LISTENING", "ESCUCHANDO"); value = String (CharPointer_UTF8 ("\xe2\x80\xa6")); }
        else                   { title = tr ("REFERENCE", "REFERENCIA"); value = hasRef ? theme::fmt1 (refDb) + " RMS" : String (CharPointer_UTF8 ("\xe2\x80\x94")); }
        g.setFont (theme::caps (8.5f));
        g.setColour (theme::textDim);
        g.drawText (title, Rectangle<float> (662.0f, 427.0f, 66.0f, 12.0f), Justification::centredLeft, false);
        g.setFont (theme::bold (12.5f));
        g.setColour (theme::text);
        g.drawText (value, Rectangle<float> (662.0f, 442.0f, 70.0f, 16.0f), Justification::centredLeft, false);

        // AUTO preset: what it recognised (drums, bass/808, melodic)
        if (kPresets[currentPreset()].style == 4)
        {
            const int cls = proc.readings().autoClass.load();
            const String what = cls == 2 ? tr ("DRUMS", "BATER\xc3\x8d" "A")
                              : cls == 1 ? tr ("BASS / 808", "BAJO / 808")
                              : cls == 0 ? tr ("MELODIC", "MEL\xc3\x93" "DICO")
                                         : tr ("DETECTING", "DETECTANDO");
            auto f = theme::caps (8.5f, 0.12f);
            for (float px = 8.5f; px > 6.0f && theme::textWidth (f, what) > 70.0f; px -= 0.5f)
                f = theme::caps (px - 0.5f, 0.12f);
            g.setFont (f);
            g.setColour (cls < 0 ? theme::textDim : theme::accentA);
            g.drawText (what, Rectangle<float> (662.0f, 459.0f, 72.0f, 12.0f), Justification::centredLeft, false);
        }
    }

    // ---------------------------------------------------------------- footer
    {
        const Rectangle<float> band (0.0f, 496.0f, W, 32.0f);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRect (band);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.fillRect (0.0f, 496.0f, W, 1.0f);

        const auto fb = theme::caps (11.0f), fr = theme::regular (11.0f, 0.08f);
        float x = 20.0f;
        g.setFont (fb); g.setColour (theme::text);
        g.drawText ("UNITY", Rectangle<float> (x, 496.0f, 80.0f, 32.0f), Justification::centredLeft, false);
        x += theme::textWidth (fb, "UNITY") + 1.0f;
        g.setColour (theme::accentA);
        g.drawText ("FLOW", Rectangle<float> (x, 496.0f, 80.0f, 32.0f), Justification::centredLeft, false);
        x += theme::textWidth (fb, "FLOW") + 6.0f;
        g.setFont (fr); g.setColour (theme::textMid);
        g.drawText ("v" + String (JucePlugin_VersionString), Rectangle<float> (x, 496.0f, 60.0f, 32.0f), Justification::centredLeft, false);

        if (updState == UpdState::available)
        {
            const String msg = tr ("New version ", "Nueva versi\xc3\xb3n ") + updInfo.latest + tr (" available  \xc2\xb7  ", " disponible  \xc2\xb7  ");
            const String link = tr ("Download", "Descargar");
            const auto fm = theme::medium (11.0f, 0.04f), fl2 = theme::bold (11.0f, 0.04f);
            const float wm = theme::textWidth (fm, msg), wl = theme::textWidth (fl2, link);
            float ux = 384.0f - (wm + wl + 16.0f) * 0.5f;
            g.setColour (theme::accentA.withAlpha (0.25f + 0.25f * (0.5f + 0.5f * std::sin (pulse))));
            g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre ({ ux + 4.0f, 512.0f }));
            g.setColour (theme::accentA);
            g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ ux + 4.0f, 512.0f }));
            ux += 16.0f;
            g.setFont (fm); g.setColour (theme::text);
            g.drawText (msg, Rectangle<float> (ux, 496.0f, wm + 2.0f, 32.0f), Justification::centredLeft, false);
            g.setFont (fl2); g.setColour (theme::accentA);
            g.drawText (link, Rectangle<float> (ux + wm, 496.0f, wl + 2.0f, 32.0f), Justification::centredLeft, false);
            g.fillRect (ux + wm, 519.0f, wl, 1.0f);
        }
        else
        {
            g.setFont (theme::regular (10.5f, 0.04f));
            g.setColour (theme::textMid);
            g.drawText (tr ("Insert first in the chain  \xc2\xb7  Same level in, same level out",
                            "Ins\xc3\xa9rtalo primero en la cadena  \xc2\xb7  Mismo nivel entra, mismo nivel sale"),
                        Rectangle<float> (150.0f, 496.0f, 468.0f, 32.0f), Justification::centred, true);
        }

        g.setFont (fb); g.setColour (theme::text);
        g.drawText ("PEACE AUDIO LABS", Rectangle<float> (560.0f, 496.0f, 240.0f, 32.0f), Justification::centredRight, false);
    }
}

void UnityFlowEditor::paintPanelOver (Graphics& g)
{
    // value inside the big target knob
    const String value = (targetAuto && ! hasRef) ? String (CharPointer_UTF8 ("\xe2\x80\x94")) : theme::fmt1 (targetDb);
    g.setFont (theme::bold (28.0f));
    g.setColour (theme::text);
    g.drawText (value, Rectangle<float> (350.0f, 326.0f, 120.0f, 34.0f), Justification::centred, false);
    g.setFont (theme::caps (9.5f));
    g.setColour (theme::accentA);
    g.drawText (targetAuto ? String (CharPointer_UTF8 ("AUTO \xc2\xb7 UNITY")) : String ("dBFS RMS"),
                Rectangle<float> (350.0f, 362.0f, 120.0f, 13.0f), Justification::centred, false);
}

//==============================================================================
void UnityFlowEditor::applyLanguage()
{
    gainTitleHit.setTooltip (tr ("Click to show applied gain, input or output level",
                                 "Clic para ver ganancia aplicada, nivel de entrada o de salida"));
    presetButton.setTooltip ("Presets");
    bypassButton.setTooltip (tr ("Bypass", "Bypass (comparar con el original)"));
    gearButton.setTooltip (tr ("Settings: language, updates, tutorial", "Configuraci\xc3\xb3n: idioma, actualizaciones, tutorial"));
    updateHit.setTooltip (tr ("Downloads the installer. Close your DAW before installing.",
                              "Descarga el instalador. Cierra tu DAW antes de instalar."));
    targetPill.setTooltip (tr ("AUTO: the track keeps its own average level (Unity)",
                               "AUTO: la pista mantiene su propio nivel promedio (Unity)"));
    thresholdPill.setTooltip (tr ("AUTO: threshold follows the noise floor. Drag the knob for manual, double-click for AUTO",
                                  "AUTO: el umbral sigue el ruido de fondo. Arrastra la perilla para manual, doble clic para AUTO"));
    targetKnob.setTooltip (tr ("Drag for a manual target, double-click for AUTO",
                               "Arrastra para un objetivo manual, doble clic para AUTO"));
    thresholdKnob.setTooltip (tr ("Drag for a manual threshold, double-click for AUTO",
                                  "Arrastra para un umbral manual, doble clic para AUTO"));
    history.setSpanish (spanish);
    analyzeButton.setSpanish (spanish);
    tutorial.setSpanish (spanish);
    panel.repaint();
}

void UnityFlowEditor::setSpanish (bool es, bool save)
{
    spanish = es;
    if (save && settings != nullptr)
        settings->setValue ("language", es ? "es" : "en");
    applyLanguage();
}

void UnityFlowEditor::showSettingsMenu()
{
    PopupMenu menu;
    menu.addSectionHeader (tr ("LANGUAGE", "IDIOMA"));
    menu.addItem (1, "English", true, ! spanish);
    menu.addItem (2, String (CharPointer_UTF8 ("Espa\xc3\xb1ol")), true, spanish);
    menu.addSectionHeader (tr ("UPDATES", "ACTUALIZACIONES"));
    menu.addItem (10, updateStatusText(), false, false);
    if (updState == UpdState::available)
        menu.addItem (11, tr ("Download version ", "Descargar versi\xc3\xb3n ") + updInfo.latest);
    menu.addItem (12, tr ("Check now", "Buscar ahora"), updState != UpdState::checking);
    menu.addItem (13, tr ("Check automatically", "Buscar autom\xc3\xa1ticamente"), true,
                  settings != nullptr && settings->getBoolValue ("checkUpdates", true));
    menu.addSeparator();
    menu.addItem (3, tr ("Show tutorial", "Ver tutorial"));

    SafePointer<UnityFlowEditor> safe (this);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&gearButton).withMinimumWidth (180),
                        [safe] (int result)
                        {
                            if (safe == nullptr || result <= 0) return;
                            if (result == 1 || result == 2) safe->setSpanish (result == 2);
                            else if (result == 3)           safe->startTutorial();
                            else if (result == 11)          safe->updateHit.triggerClick();
                            else if (result == 12)          safe->startUpdateCheck (true);
                            else if (result == 13 && safe->settings != nullptr)
                            {
                                const bool on = ! safe->settings->getBoolValue ("checkUpdates", true);
                                safe->settings->setValue ("checkUpdates", on);
                                if (on) safe->startUpdateCheck (true);
                                else  { safe->updState = UpdState::off; safe->updateHit.setVisible (false); safe->panel.repaint(); }
                            }
                        });
}

//==============================================================================
void UnityFlowEditor::startUpdateCheck (bool userRequested)
{
    if (settings == nullptr) return;
    const bool autoOn = settings->getBoolValue ("checkUpdates", true);

    if (! userRequested)
    {
        if (! autoOn) { updState = UpdState::off; return; }

        // at most one online check every 12 hours; otherwise reuse the last answer
        const auto last = settings->getValue ("lastCheckMs").getLargeIntValue();
        const auto cached = settings->getValue ("latestVersion");
        if (cached.isNotEmpty() && Time::currentTimeMillis() - last < (int64) 12 * 3600 * 1000)
        {
            updates::Info info;
            info.ok = true;
            info.latest = cached;
            info.url = settings->getValue ("latestUrl", updates::releasesPage);
            info.newer = updates::compareVersions (cached, JucePlugin_VersionString) > 0;
            applyUpdateInfo (info, true);
            return;
        }
    }

    updState = UpdState::checking;
    SafePointer<UnityFlowEditor> safe (this);
    updateChecker.check ([safe] (updates::Info info)
    {
        if (safe != nullptr)
            safe->applyUpdateInfo (info, false);
    });
}

void UnityFlowEditor::applyUpdateInfo (const updates::Info& info, bool fromCache)
{
    if (info.ok && ! fromCache && settings != nullptr)
    {
        settings->setValue ("latestVersion", info.latest);
        settings->setValue ("latestUrl", info.url);
        settings->setValue ("lastCheckMs", String (Time::currentTimeMillis()));
    }
    updInfo = info;
    updState = ! info.ok ? UpdState::failed : (info.newer ? UpdState::available : UpdState::upToDate);
    updateHit.setVisible (updState == UpdState::available);
    panel.repaint (0, 496, theme::baseWidth, 32);
}

String UnityFlowEditor::updateStatusText() const
{
    switch (updState)
    {
        case UpdState::off:       return tr ("Automatic check is off", "B\xc3\xbasqueda autom\xc3\xa1tica desactivada");
        case UpdState::checking:  return tr ("Checking for updates...", "Buscando actualizaciones...");
        case UpdState::failed:    return tr ("Could not check (offline?)", "No se pudo comprobar (\xc2\xbfsin internet?)");
        case UpdState::upToDate:  return tr ("Up to date (version ", "Al d\xc3\xad" "a (versi\xc3\xb3n ") + String (JucePlugin_VersionString) + ")";
        case UpdState::available: return tr ("New version ", "Nueva versi\xc3\xb3n ") + updInfo.latest + tr (" available", " disponible");
        case UpdState::idle:      break;
    }
    return tr ("Version ", "Versi\xc3\xb3n ") + String (JucePlugin_VersionString);
}

std::vector<TutorialOverlay::Step> UnityFlowEditor::tutorialSteps() const
{
    return {
        { {},
          { "Welcome to UnityFlow", "Bienvenido a UnityFlow" },
          { "Automatic gain staging: UnityFlow listens to your track and keeps it at a steady level, note after note, while the overall level stays the same as the original (Unity). This quick tour shows what each control does.",
            "Ganancia autom\xc3\xa1tica: UnityFlow escucha tu pista y la mantiene a un nivel parejo, nota tras nota, sin cambiar el nivel general del original (Unity). Este recorrido r\xc3\xa1pido te muestra para qu\xc3\xa9 sirve cada control." } },
        { Rectangle<float> (306.0f, 13.0f, 150.0f, 30.0f),
          { "Presets", "Presets" },
          { "Leave it on Auto: while analysing, UnityFlow recognises drums, bass / 808 or melodic sounds and voices, and levels each one the natural way (you see what it found under REFERENCE). The other presets set the speed by hand.",
            "D\xc3\xa9jalo en Auto: al analizar, UnityFlow reconoce bater\xc3\xad" "a, bajo / 808 o sonidos mel\xc3\xb3" "dicos y voces, y nivela cada uno de forma natural (ver\xc3\xa1s lo que detect\xc3\xb3 bajo REFERENCIA). Los dem\xc3\xa1s presets fijan la velocidad a mano." } },
        { Rectangle<float> (464.0f, 13.0f, 30.0f, 30.0f),
          { "Bypass", "Bypass" },
          { "Turns the processing off so you can compare with the original sound.",
            "Apaga el procesamiento para comparar con el sonido original." } },
        { Rectangle<float> (500.0f, 14.0f, 158.0f, 28.0f),
          { "Status light", "Luz de estado" },
          { "Shows what the plug-in is doing: UNITY \xc2\xb7 AUTO (leveling), LEARNING (measuring the track), LOCKED (reference fixed), MANUAL TARGET or BYPASSED.",
            "Indica qu\xc3\xa9 est\xc3\xa1 haciendo el plug-in: UNITY \xc2\xb7 AUTO (nivelando), APRENDIENDO (midiendo la pista), FIJADO (referencia fija), OBJETIVO MANUAL o EN BYPASS." } },
        { Rectangle<float> (84.0f, 64.0f, 652.0f, 158.0f),
          { "History", "Historial" },
          { "The last seconds of your track. LEVEL shows input (grey) against output (mint) and the target line; GAIN shows how much UnityFlow is raising or lowering the volume.",
            "Los \xc3\xbaltimos segundos de tu pista. NIVEL muestra la entrada (gris) contra la salida (menta) y la l\xc3\xadnea del objetivo; GANANCIA muestra cu\xc3\xa1nto sube o baja UnityFlow el volumen." } },
        { Rectangle<float> (16.0f, 64.0f, 60.0f, 424.0f),
          { "IN / OUT meters", "Medidores IN / OUT" },
          { "Left: the level coming in. Right (OUT): the level coming out, already leveled. Thin bars are peaks, wide bars are RMS.",
            "Izquierda: el nivel que entra. Derecha (OUT): el nivel que sale, ya nivelado. Las barras finas son picos y las anchas el RMS." } },
        { rGain,
          { "Applied gain", "Ganancia aplicada" },
          { "How many dB UnityFlow is boosting (mint) or cutting (amber) right now. Click the title to switch between applied gain, input level and output level.",
            "Cu\xc3\xa1ntos dB est\xc3\xa1 subiendo (menta) o bajando (\xc3\xa1mbar) UnityFlow en este momento. Haz clic en el t\xc3\xadtulo para cambiar entre ganancia aplicada, nivel de entrada y de salida." } },
        { rTarget,
          { "Target level", "Nivel objetivo" },
          { "The level every note is brought to. In AUTO it is the average of your own track, so the mix balance stays the same. Drag the knob for a fixed MANUAL target; double-click it (or click the pill) to go back to AUTO.",
            "El nivel al que se lleva cada nota. En AUTO es el promedio de tu propia pista, as\xc3\xad el balance de la mezcla no cambia. Arrastra la perilla para un objetivo MANUAL fijo; doble clic (o clic en la pastilla) para volver a AUTO." } },
        { rThresh,
          { "Threshold", "Umbral" },
          { "Audio below this level (noise, breaths, room) is left alone and never raised. In AUTO it follows the noise floor; drag the small knob to set it by hand.",
            "El audio por debajo de este nivel (ruido, respiraciones, sala) se deja tal cual y nunca se sube. En AUTO sigue el ruido de fondo; arrastra la perilla peque\xc3\xb1" "a para fijarlo a mano." } },
        { rOutput,
          { "Output", "Salida" },
          { "Peak, RMS and dynamics of the result. \xce\x94 vs input shows the difference between output and input: close to 0 dB means same level in, same level out.",
            "Pico, RMS y din\xc3\xa1mica del resultado. \xce\x94 vs entrada muestra la diferencia entre salida y entrada: cerca de 0 dB significa mismo nivel entra, mismo nivel sale." } },
        { rAnalyze,
          { "Analyze", "Analizar" },
          { "Play the track and press ANALYZE: UnityFlow learns its level and locks it as the reference (LOCKED). Press RE-ANALYZE if the part changes a lot. Without it, the reference adapts by itself.",
            "Reproduce la pista y pulsa ANALIZAR: UnityFlow aprende su nivel y lo fija como referencia (FIJADO). Pulsa RE-ANALIZAR si la parte cambia mucho. Sin analizar, la referencia se adapta sola." } },
        { Rectangle<float> (626.0f, 500.0f, 24.0f, 24.0f),
          { "Settings", "Configuraci\xc3\xb3n" },
          { "Change the language (English / Espa\xc3\xb1ol), choose whether UnityFlow checks for updates, and replay this tour whenever you want. When a new version is out, a notice with a Download link appears in this bar.",
            "Cambia el idioma (English / Espa\xc3\xb1ol), elige si UnityFlow busca actualizaciones y vuelve a ver este recorrido cuando quieras. Cuando salga una versi\xc3\xb3n nueva, en esta barra aparecer\xc3\xa1 un aviso con el enlace Descargar." } },
        { {},
          { "Ready!", "\xc2\xa1Listo!" },
          { "Tip: insert UnityFlow first in the chain, before compressors and EQ. Hover over any control to see a short hint.",
            "Consejo: inserta UnityFlow primero en la cadena, antes de compresores y ecualizadores. Pasa el mouse sobre cualquier control para ver una ayuda corta." } },
    };
}

void UnityFlowEditor::startTutorial()
{
    PopupMenu::dismissAllActiveMenus();
    tutorial.start (tutorialSteps(), spanish);
}

void UnityFlowEditor::showTutorialStep (int step)
{
    if (step < 0) { tutorial.setVisible (false); return; }
    tutorial.start (tutorialSteps(), spanish);
    tutorial.goTo (step);
}
