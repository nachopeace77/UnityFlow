// UnityFlow - renders the real plug-in interface to a PNG (used for the installer artwork).
// Runs the processor with a vocal-like test signal until the reference is learned,
// then saves the editor at 2x.  Usage: UnityFlowSnapshot <output.png>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <random>

static void feed (UnityFlowProcessor& p, double fs, double seconds, double& t, double& ph,
                  std::mt19937& rng, bool pumpUi)
{
    std::normal_distribution<double> n (0, 1);
    const int block = (int) (fs / 30.0);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    const int frames = (int) (seconds * 30.0);
    for (int f = 0; f < frames; ++f)
    {
        for (int i = 0; i < block; ++i, t += 1.0 / fs)
        {
            const bool pause = std::fmod (t, 2.6) > 2.1;
            const double lvl = -30.0 + 5.0 * std::sin (t * 0.7) + 3.0 * std::sin (t * 2.3);
            const double amp = std::pow (10.0, lvl / 20.0) * 1.41;
            ph += 2.0 * juce::MathConstants<double>::pi * 190.0 / fs;
            const double env = 0.55 + 0.45 * std::sin (2.0 * juce::MathConstants<double>::pi * 4.5 * t);
            const double v = pause ? 0.0 : amp * env * env * (0.6 * std::sin (ph) + 0.3 * std::sin (2 * ph) + 0.2 * std::sin (3.01 * ph));
            const double noise = std::pow (10.0, -64.0 / 20.0) * n (rng);
            buf.setSample (0, i, (float) (v + noise));
            buf.setSample (1, i, (float) (0.9 * v + noise));
        }
        p.processBlock (buf, midi);
        if (pumpUi)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (2);
    }
}

int main (int argc, char* argv[])
{
    const juce::String outPath = argc > 1 ? juce::String (argv[1]) : juce::String ("ui_locked.png");
    juce::ScopedJuceInitialiser_GUI init;
    bool ok = false;
    {
        const double fs = 48000.0;
        auto proc = std::make_unique<UnityFlowProcessor>();
        proc->setPlayConfigDetails (2, 2, fs, 1600);
        proc->prepareToPlay (fs, 1600);

        std::mt19937 rng (3);
        double t = 0, ph = 0;
        feed (*proc, fs, 6.0, t, ph, rng, false);

        std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditorAndMakeActive());
        ed->setSize (820, 528);
        if (auto* ue = dynamic_cast<UnityFlowEditor*> (ed.get()))
        {
            // UF_LANG=es|en (not saved), UF_TOUR=<step> shows that tutorial step, otherwise the tour is hidden
            const auto lang = juce::SystemStats::getEnvironmentVariable ("UF_LANG", {});
            if (lang.isNotEmpty()) ue->setSpanish (lang == "es", false);
            ue->showTutorialStep (juce::SystemStats::getEnvironmentVariable ("UF_TOUR", "-1").getIntValue());
            const auto upd = juce::SystemStats::getEnvironmentVariable ("UF_UPDATE", {});   // e.g. 2.0.4: show the notice
            if (upd.isNotEmpty()) ue->showUpdateNoticeForSnapshot (upd);
        }
        feed (*proc, fs, 25.0, t, ph, rng, true);

        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (outPath);
        f.deleteFile();
        {
            juce::FileOutputStream out (f);
            juce::PNGImageFormat png;
            ok = out.openedOk() && png.writeImageToStream (img, out);
        }
        std::printf ("%s %s (%dx%d), reference locked: %d\n", ok ? "saved" : "FAILED",
                     f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(),
                     (int) proc->readings().referenceLocked.load());

        proc->editorBeingDeleted (ed.get());
        ed.reset();
        proc.reset();
    }
    return ok ? 0 : 1;
}
