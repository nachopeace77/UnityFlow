// Offline tests for uf::Engine. Build: g++ -O2 -std=c++17 -ISource Tests/EngineTests.cpp
#define _USE_MATH_DEFINES
#include <cmath>
#include "dsp/UnityEngine.h"
#include <cstdio>
#include <random>
#include <vector>

static int failures = 0;
static void check (const char* name, bool ok, double value)
{
    std::printf ("%s %-58s %8.2f\n", ok ? "PASS" : "FAIL", name, value);
    if (! ok) ++failures;
}

static double db (double p) { return p > 1e-20 ? 10.0 * std::log10 (p) + 3.0103 : -150.0; }

struct Signal
{
    std::vector<float> L, R;
    std::vector<char> voiced;   // 1 where programme (not pause)
};

// Vocal-like: phrases with random levels, syllables, pauses with noise floor
static Signal makeVocal (double fs, double seconds, double phraseSpreadDb, double baseDb, unsigned seed, double chorusBoostDb = 0)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> u (0, 1);
    std::normal_distribution<double> n (0, 1);
    const int N = (int) (fs * seconds);
    Signal s; s.L.resize (N); s.R.resize (N); s.voiced.resize (N);
    double t = 0; int i = 0;
    double ph = 0, lp = 0;
    while (i < N)
    {
        const bool pause = u (rng) < 0.3;
        const int len = (int) (fs * (pause ? 0.3 + 0.6 * u (rng) : 1.2 + 1.8 * u (rng)));
        const double levelDb = baseDb + (u (rng) * 2 - 1) * phraseSpreadDb
                               + ((i / fs > seconds * 0.5 && i / fs < seconds * 0.75) ? chorusBoostDb : 0.0);
        const double amp = std::pow (10.0, levelDb / 20.0) * 1.41;
        const double syl = 3.5 + 2.5 * u (rng);
        for (int k = 0; k < len && i < N; ++k, ++i)
        {
            t = i / fs;
            const double noise = std::pow (10.0, -66.0 / 20.0) * n (rng);
            double v = 0;
            if (! pause)
            {
                ph += 2 * M_PI * (180 + 40 * std::sin (t * 1.3)) / fs;
                const double env = 0.55 + 0.45 * std::sin (2 * M_PI * syl * t);
                const double carrier = 0.6 * std::sin (ph) + 0.3 * std::sin (2 * ph) + 0.25 * std::sin (3.01 * ph);
                lp += 0.2 * (n (rng) - lp);
                v = amp * env * env * (carrier + 0.15 * lp);
            }
            s.L[(size_t) i] = (float) (v + noise);
            s.R[(size_t) i] = (float) (0.92 * v + noise);
            s.voiced[(size_t) i] = pause ? 0 : 1;
        }
    }
    return s;
}

struct Result
{
    std::vector<float> L, R;
    std::vector<double> gain;      // per 10 ms
    double analyzeDoneSec = -1;
};

static Result run (uf::Engine& e, const Signal& s, const uf::Settings& st, double fs)
{
    Result r; r.L = s.L; r.R = s.R;
    const int block = 512;
    const int N = (int) s.L.size();
    for (int i = 0; i < N; i += block)
    {
        const int n = std::min (block, N - i);
        float* ch[2] = { r.L.data() + i, r.R.data() + i };
        e.process (ch, 2, n, st);
        r.gain.push_back (e.getGainDb());
        if (r.analyzeDoneSec < 0 && e.readings.referenceLocked.load())
            r.analyzeDoneSec = i / fs;
    }
    return r;
}

// gated (voiced) RMS of a signal over [from, to)
static double gatedRms (const std::vector<float>& L, const std::vector<float>& R, const std::vector<char>& v, int from, int to, int lat, bool wantVoiced)
{
    double acc = 0; long n = 0;
    for (int i = from; i < to; ++i)
    {
        const int src = i - lat;
        if (src < 0 || v[(size_t) src] != (wantVoiced ? 1 : 0)) continue;
        acc += 0.5 * ((double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i]);
        ++n;
    }
    return db (acc / std::max (1L, n));
}

// std dev (dB) of the RMS of each voiced phrase
static double phraseSpread (const std::vector<float>& L, const std::vector<float>& R, const std::vector<char>& v, int from, int to, int lat)
{
    std::vector<double> vals; double acc = 0; long n = 0; bool in = false;
    for (int i = from; i < to; ++i)
    {
        const int src = i - lat; const bool vo = src >= 0 && v[(size_t) src];
        if (vo) { acc += 0.5 * ((double) L[(size_t) i] * L[(size_t) i] + (double) R[(size_t) i] * R[(size_t) i]); ++n; in = true; }
        else if (in) { vals.push_back (db (acc / n)); acc = 0; n = 0; in = false; }
    }
    double m = 0; for (double x : vals) m += x; m /= std::max<size_t> (1, vals.size());
    double sd = 0; for (double x : vals) sd += (x - m) * (x - m);
    return std::sqrt (sd / std::max<size_t> (1, vals.size()));
}

static float maxAbs (const std::vector<float>& a, int from)
{
    float m = 0; for (size_t i = (size_t) from; i < a.size(); ++i) m = std::max (m, std::abs (a[i])); return m;
}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("\n=== Sample rate %.0f Hz ===\n", fs);

        // ---------------------------------------------------- 1. rap vocal, unity
        {
            auto sig = makeVocal (fs, 150, 6.0, -26.0, 7);
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 0; st.rangeDb = 12;
            auto r = run (e, sig, st, fs);
            const int lat = e.getLatencySamples();
            const int from = (int) (fs * 60), to = (int) sig.L.size();
            const double inV = gatedRms (sig.L, sig.R, sig.voiced, from, to, 0, true);
            const double outV = gatedRms (r.L, r.R, sig.voiced, from, to, lat, true);
            const double outP = gatedRms (r.L, r.R, sig.voiced, from, to, lat, false);
            const double sdIn = phraseSpread (sig.L, sig.R, sig.voiced, from, to, 0);
            const double sdOut = phraseSpread (r.L, r.R, sig.voiced, from, to, lat);
            check ("Rap: analysis stops by itself within 4-20 s", r.analyzeDoneSec > 4 && r.analyzeDoneSec < 20, r.analyzeDoneSec);
            // fast note-to-note leveling of a very uneven take (+/-6 dB phrases): within 0.8 dB
            check ("Rap: output average = input average (|dB| < 0.8)", std::abs (outV - inV) < 0.8, outV - inV);
            check ("Rap: phrases more even (spread -30% or < 1 dB)", sdOut < sdIn * 0.7 || sdOut < 1.0, sdOut - sdIn);
            check ("Rap: pauses stay at noise level (< -55 dBFS RMS)", outP < -55.0, outP);
            check ("Rap: never above -0.3 dBFS", maxAbs (r.L, 0) <= 0.9661f && maxAbs (r.R, 0) <= 0.9661f, 20 * std::log10 (std::max (maxAbs (r.L, 0), maxAbs (r.R, 0))));
            // gain speed measured over >= 100 ms (shorter spans only see the 10 ms control steps)
            const size_t span = (size_t) std::ceil (0.1 * fs / 512.0);
            double maxStep = 0; for (size_t k = span; k < r.gain.size(); ++k) maxStep = std::max (maxStep, std::abs (r.gain[k] - r.gain[k - span]) / (span * 512.0 / fs));
            check ("Rap: gain moves smoothly (60 dB/s cap, 10 ms steps)", maxStep < 65, maxStep);
            check ("Rap: reported delta ~ 0 dB (|dB| < 0.8)", std::abs (e.readings.deltaDb.load()) < 0.8, e.readings.deltaDb.load());
            std::printf ("     in %.2f / out %.2f dB RMS, spread %.2f -> %.2f dB, ref %.2f, thr %.1f, noise %.1f\n",
                         inV, outV, sdIn, sdOut, e.readings.referenceDb.load(), e.readings.thresholdDb.load(), e.readings.noiseFloorDb.load());
        }

        // ---------------------------------------------------- 2. sung vocal with loud chorus
        {
            auto sig = makeVocal (fs, 160, 3.0, -24.0, 11, 7.0);
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 1; st.rangeDb = 10;
            auto r = run (e, sig, st, fs);
            const int lat = e.getLatencySamples();
            const int c0 = (int) (fs * 90), c1 = (int) (fs * 118);
            const double inC = gatedRms (sig.L, sig.R, sig.voiced, c0, c1, 0, true);
            const double outC = gatedRms (r.L, r.R, sig.voiced, c0, c1, lat, true);
            check ("Sung: loud chorus is brought down (dB)", outC < inC - 2.0, outC - inC);
            const double inAll = gatedRms (sig.L, sig.R, sig.voiced, (int) (fs * 30), (int) sig.L.size(), 0, true);
            const double outAll = gatedRms (r.L, r.R, sig.voiced, (int) (fs * 30), (int) sig.L.size(), lat, true);
            check ("Sung: overall average unchanged (|dB| < 1.0)", std::abs (outAll - inAll) < 1.0, outAll - inAll);
        }

        // ---------------------------------------------------- 2b. manual target
        {
            auto sig = makeVocal (fs, 60, 5.0, -30.0, 21);
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.targetAuto = false; st.targetDb = -18.0f; st.rangeDb = 24.0f; st.style = 1;
            auto r = run (e, sig, st, fs);
            const double outV = gatedRms (r.L, r.R, sig.voiced, (int) (fs * 20), (int) sig.L.size(), e.getLatencySamples(), true);
            check ("Manual: track brought to the manual target (+/-1.5 dB)", std::abs (outV + 18.0) < 1.5, outV);
        }

        // ---------------------------------------------------- 3. hot track: peak guard
        {
            auto sig = makeVocal (fs, 40, 8.0, -12.0, 5);
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 0; st.rangeDb = 12;
            auto r = run (e, sig, st, fs);
            const float pk = std::max (maxAbs (r.L, 0), maxAbs (r.R, 0));
            check ("Hot: output never above -0.3 dBFS", pk <= 0.9661f, 20 * std::log10 (pk));
        }

        // ---------------------------------------------------- 4. digital silence
        {
            Signal sig; const int N = (int) (fs * 10); sig.L.assign ((size_t) N, 0.f); sig.R = sig.L; sig.voiced.assign ((size_t) N, 0);
            uf::Engine e; e.prepare (fs, 2);
            auto r = run (e, sig, uf::Settings {}, fs);
            bool finite = true; for (float v : r.L) finite &= std::isfinite (v);
            check ("Silence: no NaN, gain stays 0", finite && std::abs (e.getGainDb()) < 1e-6, e.getGainDb());
        }

        // ---------------------------------------------------- 5. restored reference
        {
            auto sig = makeVocal (fs, 20, 4.0, -26.0, 3);
            uf::Engine e; e.prepare (fs, 2);
            e.restoreReference (-27.5f, true);
            Signal head = sig; head.L.resize ((size_t) (fs * 0.5)); head.R.resize (head.L.size()); head.voiced.resize (head.L.size());
            run (e, head, uf::Settings {}, fs);
            check ("Restore: keeps saved reference, no new analysis",
                   ! e.readings.analyzing.load() && e.readings.referenceLocked.load() && std::abs (e.readings.referenceDb.load() + 27.5f) < 0.05, e.readings.referenceDb.load());
        }

        // ---------------------------------------------------- 6. bypass = transparent (delayed)
        {
            auto sig = makeVocal (fs, 10, 6.0, -26.0, 9);
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.bypass = true;
            auto r = run (e, sig, st, fs);
            const int lat = e.getLatencySamples();
            double err = 0;
            for (size_t i = (size_t) fs; i < sig.L.size(); ++i) err = std::max (err, (double) std::abs (r.L[i] - sig.L[i - (size_t) lat]));
            check ("Bypass: output = input delayed by latency", err < 1e-6, err);
        }

        // ---------------------------------------------------- 8. AUTO: 808 detected as notes, tails kept
        {
            std::mt19937 rng (12); std::uniform_real_distribution<double> u (0, 1);
            const int N = (int) (fs * 60);
            Signal sig; sig.L.assign ((size_t) N, 0.f); sig.voiced.assign ((size_t) N, 0);
            std::vector<std::pair<int, int>> notes;
            double t = 0.5;
            while (t < 58.0)
            {
                const double d = 0.5 + 1.0 * u (rng), f = 35 + 20 * u (rng), a = std::pow (10.0, (-12 + 8 * (u (rng) - 0.5)) / 20.0);
                const int s0 = (int) (t * fs), n = (int) (d * fs);
                for (int k = 0; k < n && s0 + k < N; ++k)
                {
                    const double x = k / fs, ph = 2 * M_PI * (f * x + 0.05 * f * (1 - std::exp (-x / 0.05)));
                    const double e = std::min (1.0, x / 0.003) * std::min (1.0, (d - x) / 0.03);
                    sig.L[(size_t) (s0 + k)] += (float) (a * e * std::exp (-x / 0.6) * std::sin (ph));
                    sig.voiced[(size_t) (s0 + k)] = 1;
                }
                notes.push_back ({ s0, s0 + n });
                t += d + 0.2 * u (rng);
            }
            sig.R = sig.L;
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 0; st.rangeDb = 10;
            auto r = run (e, sig, st, fs);
            const int lat = e.getLatencySamples();
            std::vector<double> lin, lout; double decayErr = 0; int nd = 0;
            for (auto& nt : notes)
            {
                if (nt.first < fs * 20 || nt.second + lat >= N) continue;
                auto lvl = [&] (const std::vector<float>& x, int a0, int a1) { double acc = 0; for (int k = a0; k < a1; ++k) acc += (double) x[(size_t) k] * x[(size_t) k]; return db (acc / std::max (1, a1 - a0)); };
                const int body = std::min (nt.second - nt.first, (int) (0.15 * fs)), third = (nt.second - nt.first) / 3;
                lin.push_back (lvl (sig.L, nt.first, nt.first + body)); lout.push_back (lvl (r.L, nt.first + lat, nt.first + body + lat));
                const double shapeIn = lvl (sig.L, nt.second - third, nt.second) - lvl (sig.L, nt.first, nt.first + third);
                const double shapeOut = lvl (r.L, nt.second - third + lat, nt.second + lat) - lvl (r.L, nt.first + lat, nt.first + third + lat);
                decayErr += std::abs (shapeOut - shapeIn); ++nd;
            }
            auto sd = [] (const std::vector<double>& v) { double m = 0; for (double x : v) m += x; m /= v.size(); double q = 0; for (double x : v) q += (x - m) * (x - m); return std::sqrt (q / v.size()); };
            check ("AUTO 808: detected as separate notes", e.getLevelMode() == 1, e.getLevelMode());
            check ("AUTO 808: notes evened (spread -60%)", sd (lout) < 0.4 * sd (lin), sd (lout) - sd (lin));
            check ("AUTO 808: decays kept (< 0.5 dB shape change)", decayErr / nd < 0.5, decayErr / nd);
        }

        // ---------------------------------------------------- 9. AUTO: pad (no attacks) -> slow mode
        {
            const int N = (int) (fs * 40);
            Signal sig; sig.L.assign ((size_t) N, 0.f); sig.voiced.assign ((size_t) N, 1);
            std::mt19937 rng (13); std::uniform_real_distribution<double> u (0, 1);
            double t = 0.0, ph = 0.0;
            for (int i = 0; i < N; ++i)
            {
                t = i / fs;
                const double lvl = -24 + 3 * std::sin (t * 0.9) + 2 * std::sin (t * 0.37);
                ph += 2 * M_PI * 220 / fs;
                sig.L[(size_t) i] = (float) (std::pow (10.0, lvl / 20.0) * 1.41 * (0.6 * std::sin (ph) + 0.3 * std::sin (2.01 * ph)));
            }
            sig.R = sig.L;
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 0;
            run (e, sig, st, fs);
            check ("AUTO pad: detected as pad / swell", e.getLevelMode() == 3, e.getLevelMode());
        }

        // ---------------------------------------------------- 10. saved session: detected mode restored
        {
            auto sig = makeVocal (fs, 2, 4.0, -26.0, 3);
            uf::Engine e; e.prepare (fs, 2);
            e.restoreReference (-27.5f, true);
            e.restoreMode (1);
            uf::Settings st; st.style = 0;
            run (e, sig, st, fs);
            check ("Restore: detected sound type kept (levels at once)", e.getLevelMode() == 1 && e.isModeKnown(), e.getLevelMode());
        }

        // ---------------------------------------------------- 7. drums gentle: dynamics kept
        {
            const int N = (int) (fs * 30);
            Signal sig; sig.L.resize ((size_t) N); sig.voiced.assign ((size_t) N, 1);
            std::mt19937 rng (4); std::uniform_real_distribution<double> u (0, 1);
            const int beat = (int) (fs * 0.5);
            for (int i = 0; i < N; ++i)
            {
                const int k = i % beat; const double t = k / fs;
                const double vel = 0.5 + 0.1 * std::sin (i / (double) beat * 0.7);
                sig.L[(size_t) i] = (float) (vel * std::exp (-t * 18) * std::sin (2 * M_PI * (55 + 120 * std::exp (-t * 40)) * t) + 0.0004 * (u (rng) - 0.5));
            }
            sig.R = sig.L;
            uf::Engine e; e.prepare (fs, 2);
            uf::Settings st; st.style = 3; st.rangeDb = 4;
            auto r = run (e, sig, st, fs);
            double gmin = 1e9, gmax = -1e9;
            for (size_t k = r.gain.size() / 2; k < r.gain.size(); ++k) { gmin = std::min (gmin, r.gain[k]); gmax = std::max (gmax, r.gain[k]); }
            check ("Drums (gentle): gain wobble within a beat small (< 1.5 dB)", gmax - gmin < 1.5, gmax - gmin);
        }
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED", failures);
    return failures == 0 ? 0 : 1;
}
