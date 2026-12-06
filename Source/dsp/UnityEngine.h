#pragma once

// UnityFlow — Unity leveling engine (Peace Audio Labs)
//
// Header-only, no JUCE dependency, no allocation inside process().
//
//  * Measures programme level with a 300 ms rectangular RMS (AES17: a sine
//    reads its peak value), exactly like Peace Monitor.
//  * Learns the track's own average level (ANALYZE, auto-stop) or follows it
//    live, and rides the gain around it so the track comes out at the SAME
//    average level it went in ("unity"), only more even.
//  * Auto threshold from the measured noise floor: silence, breaths and noise
//    never move the gain (and never count in the averages).
//  * Levels on PERCEIVED loudness (K-weighting, ITU-R BS.1770), gated.
//  * AUTO detects the kind of sound and levels it accordingly:
//      notes (bass, 808, piano, plucks, guitars, staccato): one gain per note,
//        set at its attack and held through its decay (tails stay natural);
//      sustained (voices, rap, legato strings, synths): continuous leveling in a
//        window CENTERED on the audio (the 250 ms look-ahead sees each note first);
//      pads / swells: the widest centred window, shapes kept;
//      drums (presets): only the section level, never the hits.
//  * Peak guard: boosts are reduced so peaks stay under -1 dBFS; a 1.5 ms
//    look-ahead safety limiter at -0.3 dBFS catches anything left.
//  * Click-free bypass with constant latency.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace uf
{

struct Settings
{
    bool  targetAuto = true;   // unity: target = the track's own level
    float targetDb   = -18.0f; // manual target (dBFS RMS, AES17)
    bool  thrAuto    = true;
    float thrDb      = -50.0f; // manual threshold
    int   style      = 0;      // 0 AUTO (detects the sound), 1 sustained, 3 drums, 4 note by note
    float rangeDb    = 10.0f;  // max correction +/-
    bool  bypass     = false;
};

struct Readings
{
    std::atomic<float> inRmsDb[2], outRmsDb[2];      // per channel, AES17 300 ms
    std::atomic<float> inPeak[2], outPeak[2];        // linear, max since last read
    std::atomic<float> inRmsStereoDb { -150.f }, outRmsStereoDb { -150.f };
    std::atomic<float> gainDb { 0.f };               // gain currently applied (incl. trim/guard)
    std::atomic<float> targetDb { -150.f };          // effective target
    std::atomic<float> thresholdDb { -50.f };        // effective threshold
    std::atomic<float> noiseFloorDb { -150.f };
    std::atomic<float> referenceDb { -150.f };       // learned reference (auto target)
    std::atomic<bool>  hasReference { false };
    std::atomic<bool>  referenceLocked { false };
    std::atomic<bool>  analyzing { false };
    std::atomic<float> progress { 0.f };             // 0..1 while analyzing
    std::atomic<bool>  guardActive { false };
    std::atomic<bool>  limiting { false };
    std::atomic<float> deltaDb { 0.f };              // long-term output - input (auto target)
    std::atomic<bool>  gated { true };
    std::atomic<int>   responseIndex { 0 };          // leveling mode in use (0 sustained, 1 notes, 2 drums, 3 pads)

    Readings()
    {
        for (int c = 0; c < 2; ++c)
        {
            inRmsDb[c] = outRmsDb[c] = -150.f;
            inPeak[c] = outPeak[c] = 0.f;
        }
    }
};

class Engine
{
public:
    Engine() = default;

    // ------------------------------------------------------------------ setup
    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate > 1000.0 ? sampleRate : 44100.0;
        channels = std::clamp (numChannels, 1, 2);
        subLen = std::max (1, (int) std::lround (fs * 0.01));          // 10 ms
        lookahead = std::max (1, (int) std::lround (fs * 0.0015));     // 1.5 ms limiter
        delayLen = std::max (1, (int) std::lround (fs * kRideLookahead)); // gain decided ahead

        for (auto& d : delay)
            d.assign ((size_t) delayLen, 0.0f);
        for (auto& d : limDelay)
            d.assign ((size_t) lookahead, 0.0f);

        dqVal.assign ((size_t) (lookahead + 2), 1.0f);
        dqIdx.assign ((size_t) (lookahead + 2), 0);

        limAttack = 1.0 - std::exp (-1.0 / std::max (1.0, lookahead / 4.0));
        limRelease = 1.0 - std::exp (-1.0 / (0.08 * fs));
        gainSmooth = 1.0 - std::exp (-1.0 / (0.005 * fs));
        wetCoef = 1.0 - std::exp (-1.0 / (0.03 * fs));
        setupKWeighting();

        reset();
    }

    int getLatencySamples() const noexcept { return delayLen + lookahead; }

    void reset()
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& d : limDelay) std::fill (d.begin(), d.end(), 0.0f);
        delayPos = 0; limPos = 0;
        dqHead = dqTail = 0;
        sampleCounter = 0;

        for (auto& r : rmsRingIn)  r.fill (0.0);
        for (auto& r : rmsRingOut) r.fill (0.0);
        rmsPos = 0; rmsFilled = 0;
        accIn = { 0.0, 0.0 }; accOut = { 0.0, 0.0 };
        pkIn = { 0.f, 0.f }; pkOut = { 0.f, 0.f };
        subPos = 0;

        levelRing.fill (-150.f);
        levelPos = 0; levelCount = 0; percentileTick = 0;
        autoThr = -50.f; noiseFloor = -150.f;

        detPow = 0.0; varMean = -30.0; varVar = 9.0;
        gStar = 0.0; gBlock = 0.0; gSample = 0.0;
        gRide = 0.0; trim = 0.0; pinLT = poutLT = trimCount = trimN = 0.0; pinD = poutD = dCount = 0.0;
        pkEnvDb = -150.0; lastMaxBoost = 60.0;
        powHist.fill (0.0); actHist.fill (0); powHistPos = 0;
        limGain = 1.0;
        wet = lastSettings.bypass ? 0.0 : 1.0;
        gatedNow = true;
        for (auto& k : kState) k = {};
        accW = { 0.0, 0.0 }; accD = { 0.0, 0.0 }; xPrev = { 0.0, 0.0 }; dRing.fill (0.0);
        wRing.fill (0.0); gRing.fill (0.0); blk = 0; gRawLast = 0.0;
        lastOnset = -100; pendingOnset = -1; evSum = evCount = tailPow = 0.0;
        dropFrom = noiseAcc = 0.0; dropAt = -1; noteStart = 0; onsetIdx = 0; activeBlocks = 0;
        noiseN = 0; classifyTick = 0; candidateMode = -1; candidateCount = 0; featDrop = {}; featOverlap = {}; lowW = lowU = 0.0;
        onsetTimes.fill (-1000000);
        wSum = uSum = wCount = 0.0; wOffDb = 0.0;
    }

    // ------------------------------------------------------------- UI commands
    /** Start (or restart) the automatic analysis. Thread-safe. */
    void requestAnalyze() noexcept       { cmdAnalyze.store (true); }
    /** Cancel a running analysis without changing the reference. */
    void cancelAnalyze() noexcept        { cmdCancel.store (true); }
    /** Restore the sound type detected in a saved session (AUTO), so it levels at once. */
    void restoreMode (int mode) noexcept { pendingMode.store (mode); }
    int getLevelMode() const noexcept { return levelMode; }
    bool isModeKnown() const noexcept { return modeKnown; }

    /** Restore a saved reference (from the session). Thread-safe. */
    void restoreReference (float db, bool isLocked, float weight = 1500.0f) noexcept
    {
        pendingRefWeight.store (weight);
        pendingRefDb.store (db);
        pendingRefLocked.store (isLocked);
        cmdRestore.store (true);
    }

    Readings readings;

    // ---------------------------------------------------------------- process
    void process (float* const* ch, int numCh, int numSamples, const Settings& s)
    {
        lastSettings = s;
        numCh = std::clamp (numCh, 1, channels);
        if (numSamples <= 0)
            return;

        setupStyle (s.style);
        handleCommands();

        const float ceilLin = 0.96605f;            // -0.3 dBFS
        const double wetTarget = s.bypass ? 0.0 : 1.0;

        for (int i = 0; i < numSamples; ++i)
        {
            // ---------------- input analysis
            float x[2] = { ch[0][i], numCh > 1 ? ch[1][i] : ch[0][i] };
            for (int c = 0; c < numCh; ++c)
            {
                accIn[(size_t) c] += (double) x[c] * x[c];
                const double kw = kWeight ((size_t) c, x[c]);
                accW[(size_t) c] += kw * kw;
                const double dx = (double) x[c] - xPrev[(size_t) c];        // attack detector: the
                xPrev[(size_t) c] = x[c];                                   // high end, where a hammer,
                accD[(size_t) c] += dx * dx;                                // pick or bow attack stands out
                pkIn[(size_t) c] = std::max (pkIn[(size_t) c], std::abs (x[c]));
            }

            // ---------------- gain (smoothed per sample), decided 250 ms ahead
            gSample += gainSmooth * (gBlock - gSample);
            const double gLin = std::pow (10.0, gSample / 20.0);
            wet += wetCoef * (wetTarget - wet);
            const double gEff = 1.0 + wet * (gLin - 1.0);

            float y1[2] = { 0.0f, 0.0f };
            float peakScaled = 0.0f;
            for (int c = 0; c < numCh; ++c)
            {
                auto& d = delay[(size_t) c];
                const float xa = d[(size_t) delayPos];       // input, ride look-ahead ago
                d[(size_t) delayPos] = x[c];
                y1[c] = (float) (xa * gEff);
                peakScaled = std::max (peakScaled, std::abs (y1[c]));
            }

            // ---------------- 1.5 ms look-ahead safety limiter (stereo linked)
            const float need = peakScaled > ceilLin ? ceilLin / peakScaled : 1.0f;
            pushNeed (need);
            const double limTarget = windowMin();
            if (limTarget < limGain) limGain += limAttack * (limTarget - limGain);
            else                     limGain += limRelease * (limTarget - limGain);
            if (limGain < 0.999) limitingFlag = true;
            const double limEff = 1.0 + wet * (limGain - 1.0);

            for (int c = 0; c < numCh; ++c)
            {
                auto& b = limDelay[(size_t) c];
                const float y2 = b[(size_t) limPos];
                b[(size_t) limPos] = y1[c];
                float y = (float) (y2 * limEff);
                if (! s.bypass) y = std::clamp (y, -ceilLin, ceilLin);   // final safety
                ch[c][i] = y;
                accOut[(size_t) c] += (double) y * y;
                pkOut[(size_t) c] = std::max (pkOut[(size_t) c], std::abs (y));
            }
            limPos = (limPos + 1) % lookahead;
            delayPos = (delayPos + 1) % delayLen;
            ++sampleCounter;

            if (++subPos >= subLen)
            {
                subPos = 0;
                onSubBlock (s, numCh);
            }
        }

        // a mono bus feeding 2 meters: mirror
        if (numCh == 1)
        {
            readings.inRmsDb[1].store (readings.inRmsDb[0].load());
            readings.outRmsDb[1].store (readings.outRmsDb[0].load());
        }
    }

    // test helpers / state
    double getGainDb() const noexcept { return gSample; }
    struct Diag { double rate = 0, drop = 0, overlap = 0, noise = 0, low = 0; int want = -1; } diag;
    float getReferenceWeight() const noexcept { return (float) refCount; }

private:
    // ---------------------------------------------------------- sub-block (10 ms)
    void onSubBlock (const Settings& s, int numCh)
    {
        // ---- 300 ms RMS (30 x 10 ms), AES17
        double pIn = 0.0, pOut = 0.0;
        for (int c = 0; c < numCh; ++c)
        {
            const double mi = accIn[(size_t) c] / subLen;
            const double mo = accOut[(size_t) c] / subLen;
            rmsRingIn[(size_t) c][(size_t) rmsPos] = mi;
            rmsRingOut[(size_t) c][(size_t) rmsPos] = mo;
            accIn[(size_t) c] = accOut[(size_t) c] = 0.0;
            pIn += mi; pOut += mo;
        }
        pIn /= numCh; pOut /= numCh;                        // this 10 ms block (stereo average)
        double pW = 0.0;
        for (int c = 0; c < numCh; ++c) { pW += accW[(size_t) c] / subLen; accW[(size_t) c] = 0.0; }
        pW /= numCh;                                        // perceived (K-weighted) power of the block
        double pD = 0.0;
        for (int c = 0; c < numCh; ++c) { pD += accD[(size_t) c] / subLen; accD[(size_t) c] = 0.0; }
        pD /= numCh;
        rmsPos = (rmsPos + 1) % kRms;
        rmsFilled = std::min (rmsFilled + 1, kRms);

        double e300In[2] = { 0, 0 }, e300Out[2] = { 0, 0 };
        for (int c = 0; c < numCh; ++c)
        {
            for (int k = 0; k < rmsFilled; ++k)
            {
                e300In[c] += rmsRingIn[(size_t) c][(size_t) k];
                e300Out[c] += rmsRingOut[(size_t) c][(size_t) k];
            }
            e300In[c] /= rmsFilled; e300Out[c] /= rmsFilled;
            readings.inRmsDb[c].store (powToDb (e300In[c]));
            readings.outRmsDb[c].store (powToDb (e300Out[c]));
        }
        double p300 = 0.0, p300Out = 0.0;
        for (int c = 0; c < numCh; ++c) { p300 += e300In[c]; p300Out += e300Out[c]; }
        p300 /= numCh; p300Out /= numCh;
        const float levelDb = powToDb (p300);
        readings.inRmsStereoDb.store (levelDb);
        readings.outRmsStereoDb.store (powToDb (p300Out));

        // ---- peaks (UI consumes with exchange)
        for (int c = 0; c < numCh; ++c)
        {
            atomicMax (readings.inPeak[c], pkIn[(size_t) c]);
            atomicMax (readings.outPeak[c], pkOut[(size_t) c]);
        }
        if (numCh == 1) { atomicMax (readings.inPeak[1], pkIn[0]); atomicMax (readings.outPeak[1], pkOut[0]); }
        const float blockPeak = std::max (pkIn[0], numCh > 1 ? pkIn[1] : 0.0f);
        pkIn = { 0.f, 0.f }; pkOut = { 0.f, 0.f };

        // ---- noise floor / auto threshold (8 s history, every 100 ms)
        levelRing[(size_t) levelPos] = levelDb;
        levelPos = (levelPos + 1) % kLevels;
        levelCount = std::min (levelCount + 1, kLevels);
        if (++percentileTick >= 10)
        {
            percentileTick = 0;
            updateAutoThreshold();
        }
        const double thr = s.thrAuto ? autoThr : s.thrDb;
        readings.thresholdDb.store ((float) thr);
        readings.noiseFloorDb.store (noiseFloor);

        const bool active = levelDb > thr && rmsFilled >= 10;
        // history ring (oldest entry = the input behind the audio leaving now)
        const double pInOld = powHist[(size_t) powHistPos];
        const bool activeOld = actHist[(size_t) powHistPos] != 0;
        powHist[(size_t) powHistPos] = pIn;
        actHist[(size_t) powHistPos] = active ? 1 : 0;
        powHistPos = (powHistPos + 1) % kPowHist;
        gatedNow = ! active;
        readings.gated.store (gatedNow);

        // ---- reference learning
        if (analyzing)
        {
            if (active)
            {
                anaSum += pIn; ++anaCount;
                if (anaCount % 50 == 0)
                {
                    anaHist[(size_t) anaHistPos] = powToDb (anaSum / anaCount);
                    anaHistPos = (anaHistPos + 1) % kAnaHist;
                    anaHistCount = std::min (anaHistCount + 1, kAnaHist);
                }
                bool stable = false;
                if (anaHistCount >= kAnaHist)
                {
                    float lo = 1e9f, hi = -1e9f;
                    for (float v : anaHist) { lo = std::min (lo, v); hi = std::max (hi, v); }
                    stable = (hi - lo) <= 0.2f;
                }
                if ((anaCount >= kAnaMin && stable) || anaCount >= kAnaMax)
                {
                    reference = powToDb (anaSum / anaCount);
                    refSum = anaSum; refCount = anaCount;
                    hasRef = true; locked = true; analyzing = false;
                    pinLT = poutLT = trimN = pinD = poutD = dCount = 0.0;   // unity loop learns from the leveled part only
                    progressShown = 1.0f;
                }
                else
                {
                    // 0-70 %: first 5 s of signal; 70-99 %: waiting for a stable reading (max 15 s)
                    const float p = anaCount < kAnaMin ? 0.7f * (float) anaCount / (float) kAnaMin
                                                       : 0.7f + 0.29f * (float) (anaCount - kAnaMin) / (float) (kAnaMax - kAnaMin);
                    progressShown = std::min (0.99f, std::max (progressShown, p));
                }
            }
        }
        else if (active)
        {
            // keep integrating the whole song (like an integrated meter), so the
            // reference converges to the track's true overall average
            refSum += pIn; refCount += 1.0;
            capWeights (refSum, refCount);
            if (refCount > 150.0) { reference = powToDb (refSum / refCount); hasRef = true; }
        }

        readings.analyzing.store (analyzing);
        readings.progress.store (analyzing ? progressShown : (locked ? 1.0f : 0.0f));
        readings.referenceLocked.store (locked);
        readings.hasReference.store (hasRef);
        readings.referenceDb.store (hasRef ? (float) reference : -150.f);

        // ---- target
        const bool haveTarget = s.targetAuto ? hasRef : true;
        const double target = s.targetAuto ? reference : (double) s.targetDb;
        readings.targetDb.store (haveTarget ? (float) target : -150.f);


        // =====================================================================
        // Analysis common to every mode (10 ms blocks): perceived loudness, attacks,
        // and the features that tell what kind of instrument this is.
        // =====================================================================
        auto ring = [] (long long i) { return (size_t) ((i % kRing + kRing) % kRing); };
        wRing[ring (blk)] = pW;
        dRing[ring (blk)] = pD;
        const double gateLin = std::pow (10.0, (thr + wOffDb - 3.0103) / 10.0);
        auto at  = [&] (long long b) { return wRing[ring (b)]; };
        auto atD = [&] (long long b) { return dRing[ring (b)]; };
        auto sum3  = [&] (long long b) { return at (b) + at (b - 1) + at (b - 2); };
        auto sum3D = [&] (long long b) { return atD (b) + atD (b - 1) + atD (b - 2); };

        // attack: the last 30 ms rose > 2.5 dB over the 30 ms just before and > 3.4 dB over the
        // quietest 30 ms of the 60 ms before, on the full signal or on its high end (a hammer,
        // pick or bow attack on top of ringing notes). 30 ms sums: a 40 Hz bass wave is longer
        // than one 10 ms block.
        {
            double prevMin = 1e30, prevMinD = 1e30;
            for (int j = 3; j <= 8; ++j) { prevMin = std::min (prevMin, sum3 (blk - j)); prevMinD = std::min (prevMinD, sum3D (blk - j)); }
            const double cur = sum3 (blk), curD = sum3D (blk);
            const bool riseFull = cur > 2.2 * prevMin && cur > 1.8 * sum3 (blk - 3);
            const bool riseHigh = curD > 3.0 * prevMinD && curD > 2.2 * sum3D (blk - 3);
            if (cur > 3.0 * gateLin && (riseFull || riseHigh) && blk - lastOnset >= 6)
            {
                lastOnset = blk; pendingOnset = blk - 2;
                tailPow = prevMin / 3.0;                         // what was still ringing before
                onsetTimes[(size_t) (onsetIdx++ % 512)] = activeBlocks;   // in sounding time
            }
        }
        // a note's own level = its first 80 ms, minus what earlier notes were still ringing
        bool newNote = false; double noteLev = 0.0;
        if (pendingOnset >= 0 && blk - pendingOnset >= kEvBlocks - 1)
        {
            double acc = 0.0;
            for (long long b = pendingOnset; b <= blk; ++b) acc += at (b);
            const double noteP = acc / (double) (blk - pendingOnset + 1);
            noteLev = powToDb (std::max (noteP - tailPow, 0.25 * noteP));
            evSum += dbToPow (noteLev); evCount += 1.0;
            if (evCount > 2000.0) { evSum *= 2000.0 / evCount; evCount = 2000.0; }
            pushFeature (featOverlap, 10.0 * std::log10 ((tailPow + 1e-20) / (noteP + 1e-20)));
            dropFrom = noteP; dropAt = blk + 15;
            newNote = true; noteStart = pendingOnset;
            pendingOnset = -1;
        }
        if (blk == dropAt)
            pushFeature (featDrop, 10.0 * std::log10 (dropFrom / ((at (blk) + at (blk - 1)) * 0.5 + 1e-20)));
        if (pW > gateLin)
        {
            noiseAcc += pD / (pW + 1e-20); ++noiseN; ++activeBlocks;
            lowW += pW; lowU += pIn;                                  // perceived vs plain: < 0 dB = mostly lows
            if (activeBlocks % 2000 == 0) { lowW *= 0.5; lowU *= 0.5; }
            if (noiseN > 2000) { noiseAcc *= 2000.0 / noiseN; noiseN = 2000; }
        }
        if (s.style == 0 && ++classifyTick >= 200) { classifyTick = 0; classify(); }

        // =====================================================================
        // Gain, by mode
        // =====================================================================
        if (levelMode == kDrums)
        {
            // ---- drums: rides only the section level, never the hits or the accents
            const double detA = 1.0 - std::exp (-0.01 / detTau);
            if (detPow <= 0.0) detPow = p300;
            detPow += detA * (p300 - detPow);
            const double detDb = powToDb (detPow);
            if (active && haveTarget)
            {
                double g = target - detDb;
                g = std::abs (g) < 0.75 ? 0.0 : g - std::copysign (0.75, g);
                gStar = std::clamp (g, (double) -s.rangeDb, (double) s.rangeDb);
            }
            else if (! haveTarget)
                gStar = 0.0;
            const double ga = 1.0 - std::exp (-0.01 / gainTau);
            double next = gRide + ga * (gStar - gRide);
            const double up = slewDbPerSec * 0.01;
            gRide = std::clamp (next, gRide - up * 1.3, gRide + up);
            gRawLast = gRide;
            for (long long b = blk - 40; b <= blk; ++b) gRing[ring (b)] = gRide;   // ready for a mode change
        }
        else if (levelMode == kEvent)
        {
            // ---- note by note (piano-like decays, plucks, acoustic, bass, 808, staccato):
            //      each note's gain is set at its attack and HELD through its decay, so tails are
            //      never pulled up. Notes are evened to the track's typical note level; the
            //      long-term level is kept by the unity trim (AUTO) or set by the target (MANUAL).
            double gRaw = haveTarget ? gRawLast : 0.0;
            if (newNote && haveTarget && evCount >= 4.0)
            {
                double g = powToDb (evSum / evCount) - noteLev;
                g = std::abs (g) < 0.25 ? 0.0 : g - std::copysign (0.25, g);
                gRaw = std::clamp (g + longGain (s, target), (double) -s.rangeDb, (double) s.rangeDb);
                for (long long b = noteStart; b < blk; ++b) gRing[ring (b)] = gRaw;
            }
            gRawLast = gRaw;
            gRing[ring (blk)] = gRaw;
            const long long aIdx = blk - kPowHist;
            double gs = 0.0;
            for (int k = -2; k <= 2; ++k) gs += gRing[ring (aIdx + k)];   // 50 ms crossfade around the attack
            gRide = gs / 5.0;
        }
        else
        {
            // ---- sustained sounds (voices, bowed strings, pads, held chords): continuous
            //      leveling of the perceived loudness in a window CENTERED on the audio being
            //      leveled. gRaw(c) uses [c - H, c + H], c = blk - H; the applied gain averages
            //      gRaw over [a - S, a + S], a = blk - 25 (H + S <= 25: all of it already heard).
            //      Gated like a loudness meter: only the 10 ms blocks that carry sound count, so a
            //      note's attack or tail next to a gap is not read as "quiet".
            // pads / swells: widest centred window (H + S = 25), no lag, shapes kept
            const int H = levelMode == kSlow ? 15 : winHalf, S = levelMode == kSlow ? 10 : smoothHalf;
            const long long c = blk - H;
            double acc = 0.0; int used = 0;
            for (int k = -H; k <= H; ++k)
            {
                const double v = at (c + k);
                if (v > gateLin) { acc += v; ++used; }
            }
            double gRaw = gRawLast;                                // held through gaps and silence
            if (! haveTarget)
                gRaw = 0.0;
            else if (at (c) > gateLin && used * 10 >= (2 * H + 1) * 4 && rmsFilled >= 10)
            {
                const double lw = powToDb (acc / used);
                // calibration: perceived (K-weighted, gated) reading vs the plain 300 ms RMS the
                // target is expressed in, averaged over the whole track
                if (active)
                {
                    wSum += acc / used; uSum += p300; wCount += 1.0;
                    if (wCount > kCap) { const double k = kCap / wCount; wSum *= k; uSum *= k; wCount = kCap; }
                    if (wCount > 50.0 && uSum > 1e-20) wOffDb = 10.0 * std::log10 (wSum / uSum);
                }
                double g = (target + wOffDb) - lw;
                g = std::abs (g) < 0.25 ? 0.0 : g - std::copysign (0.25, g);   // tiny dead band
                gRaw = std::clamp (g, (double) -s.rangeDb, (double) s.rangeDb);
            }
            gRawLast = gRaw;
            gRing[ring (c)] = gRaw;
            for (long long b = c + 1; b <= blk; ++b) gRing[ring (b)] = gRaw;   // ready for a mode change
            const long long aIdx = blk - kPowHist;
            double gs = 0.0;
            for (int k = -S; k <= S; ++k) gs += gRing[ring (aIdx + k)];
            gRide = gs / (2 * S + 1);
        }
        ++blk;
        readings.responseIndex.store (levelMode);

        // AUTO: no leveling until the sound type is known (about 6-12 s of sound), so a
        // decaying 808 or piano is never treated as a held sound, not even at the start
        if (styleIndex == 0 && ! modeKnown)
            gRide = 0.0;

        // ---- unity trim: long-term output average == input average
        if (s.targetAuto && active && haveTarget)
        {
            // Closed loop on the REAL output, time-aligned with the input that
            // produced it (250 ms look-ahead): long-term output == input.
            const double pInAligned = pInOld;
            const bool alignedActive = activeOld;
            trimCount += 1.0;
            if (alignedActive && trimCount > 100.0)
            {
                // Whole-song memory (cumulative, sliding after 3 min) so sections inside
                // the song are still evened out; the current trim is divided out of the
                // measured output, so there is no wind-up.
                pinLT += pInAligned; poutLT += pOut / dbToPow (trimApplied); trimN += 1.0;
                if (trimN > kCap) { const double k = kCap / trimN; pinLT *= k; poutLT *= k; trimN = kCap; }
                const double want = std::clamp ((double) powToDb (pinLT) - powToDb (poutLT), -6.0, 6.0);
                trim += (1.0 - std::exp (-0.01 / 3.0)) * (want - trim);
            }
        }
        else if (! s.targetAuto)
            trim += 0.01 * (0.0 - trim);

        double gTotal = gRide + trim;

        // ---- peak guard: boosts never push peaks over -1 dBFS
        const double pkDb = blockPeak > 1e-9f ? 20.0 * std::log10 ((double) blockPeak) : -150.0;
        pkEnvDb = std::max (pkDb, pkEnvDb - 0.067);
        const double maxBoost = -1.0 - pkEnvDb;
        lastMaxBoost = maxBoost;
        double gApplied = gTotal;
        if (gTotal > 0.0)
            gApplied = std::min (gTotal, std::max (0.0, maxBoost));
        readings.guardActive.store (! s.bypass && gTotal > gApplied + 0.1);

        // final smoothing: never faster than 60 dB/s (note-by-note mode: the change happens in
        // the 50 ms around an attack, up to 2 dB / 10 ms). The peak guard sees peaks 250 ms
        // ahead, so a guard cut lands before the peak (the -0.3 dBFS limiter catches the rest)
        const double maxStep = levelMode == kEvent ? 2.0 : 0.6;
        gBlock = std::clamp (gApplied, gBlock - maxStep, gBlock + maxStep);
        trimApplied = (s.targetAuto ? trim : 0.0);
        readings.gainDb.store (s.bypass ? 0.0f : (float) gSample);

        // ---- delta (final output vs the input that produced it, active blocks only)
        if (activeOld && ! s.bypass)
        {
            pinD += pInOld; poutD += pOut; dCount += 1.0;
            if (dCount > kCap) { const double k = kCap / dCount; pinD *= k; poutD *= k; dCount = kCap; }
            readings.deltaDb.store ((float) (powToDb (poutD) - powToDb (pinD)));
        }

        readings.limiting.store (limitingFlag);
        limitingFlag = false;
    }

    void updateAutoThreshold()
    {
        if (levelCount < 200)                       // < 2 s of audio: safe default
        {
            autoThr += 0.2 * (-50.0 - autoThr);
            return;
        }
        std::copy (levelRing.begin(), levelRing.begin() + levelCount, scratch.begin());
        auto first = scratch.begin(), last = scratch.begin() + levelCount;
        auto p10 = first + (levelCount * 10) / 100;
        std::nth_element (first, p10, last);
        const float nf = *p10;
        auto p70 = first + (levelCount * 70) / 100;
        std::nth_element (first, p70, last);
        const float prog = *p70;
        noiseFloor = nf;
        const double want = std::clamp ((double) std::min (nf + 12.0f, prog - 20.0f), -70.0, -30.0);
        autoThr += 0.1 * (want - autoThr);
    }

    void handleCommands()
    {
        if (const int m = pendingMode.exchange (-1); m >= 0 && m <= kSlow && styleIndex == 0)
        {
            levelMode = m; modeKnown = true; candidateMode = m; candidateCount = 3;
        }
        if (cmdRestore.exchange (false))
        {
            reference = pendingRefDb.load();
            locked = pendingRefLocked.load();
            hasRef = locked;
            refCount = locked ? std::max (1.0, (double) pendingRefWeight.load()) : 0.0;
            refSum = locked ? std::pow (10.0, (reference - 3.0103) / 10.0) * refCount : 0.0;
            analyzing = false;
            progressShown = locked ? 1.0f : 0.0f;
        }
        if (cmdCancel.exchange (false))
        {
            analyzing = false;
            progressShown = 0.0f;
        }
        if (cmdAnalyze.exchange (false))
        {
            analyzing = true;
            locked = false;
            anaSum = 0.0; anaCount = 0; refSum = 0.0; refCount = 0.0;
            pinLT = poutLT = trimCount = trimN = 0.0;
            anaHist.fill (0.f); anaHistPos = 0; anaHistCount = 0;
            progressShown = 0.0f;
        }
    }

    void setupStyle (int style)
    {
        //  0 AUTO (detects the instrument), 1 sustained fast (rap), 2 sustained,
        //  3 drums (section ride), 4 note by note (bass, 808, plucks, piano, acoustic)
        style = std::clamp (style, 0, 4);
        if (style == styleIndex) return;
        styleIndex = style;
        winHalf = style == 1 ? 7 : 10;              // window half-size H and gain smoothing
        smoothHalf = style == 1 ? 6 : 8;            // half-size S, in 10 ms blocks (H + S <= 25)
        if (style == 3)      levelMode = kDrums;
        else if (style == 4) levelMode = kEvent;
        else if (style != 0) levelMode = kContinuous;
        else { levelMode = kContinuous; candidateMode = -1; candidateCount = 0; modeKnown = false; }   // AUTO: listens first
        if (style != 0) modeKnown = true;
        detTau = 1.6; gainTau = 1.0; slewDbPerSec = 4.0;      // drums: long-term ride only
    }

    // ------------------------------------------------ instrument detection (AUTO)
    struct Feature
    {
        std::array<double, 32> v {};
        int n = 0;
        void push (double x) noexcept { v[(size_t) (n % 32)] = x; ++n; }
        double median() const noexcept
        {
            const int m = std::min (n, 32);
            if (m == 0) return 0.0;
            std::array<double, 32> c = v;
            std::nth_element (c.begin(), c.begin() + m / 2, c.begin() + m);
            return c[(size_t) (m / 2)];
        }
    };
    static void pushFeature (Feature& f, double x) noexcept { f.push (x); }

    /** Every 2 s: what kind of sound is this? Decides the leveling mode by itself
        (a new mode needs the same answer 3 times in a row).
          pads       no attacks: pads, drones, swells (widest centred window)
          drums      very noisy sound and a deep fall right after each hit
          notes      bass lines and 808 (mostly lows), separated notes, decaying
                     notes (piano, plucks, strums): one gain per note
          sustained  everything else: voices, rap, legato strings, synths */
    void classify() noexcept
    {
        if (activeBlocks < 600) return;                              // ~6 s of sound first
        int recent = 0;
        for (const auto t : onsetTimes) if (t > activeBlocks - 2000) ++recent;   // last 20 s of SOUND (silences don't count)
        const double activeSec = std::min (20.0, activeBlocks * 0.01);
        const double rate = recent / activeSec;
        const double drop = featDrop.median(), overlap = featOverlap.median();
        const double noise = noiseN > 0 ? noiseAcc / noiseN : 0.0;
        const double low = lowU > 1e-20 ? 10.0 * std::log10 ((lowW + 1e-30) / lowU) : 0.0;   // bass / 808: about -2 dB and below
        int want = kContinuous;
        if (featOverlap.n < 6 || rate < 0.25)                    want = kSlow;         // no attacks: pads, drones, swells
        else if (noise > 0.2 && drop > 10.0)                     want = kDrums;
        else if (rate > 8.0)                                     want = kContinuous;   // speech-like
        else if (low < -1.5)                                     want = kEvent;        // bass lines, 808 (mostly lows)
        else if (overlap < -25.0)                                want = kEvent;        // separated notes (staccato)
        else if (drop >= 1.5 && rate < 6.0)                      want = kEvent;        // decaying notes (piano, plucks, strums)
        else if (rate < 1.0 && overlap < -7.0)                   want = kEvent;        // struck chords
        diag = { rate, drop, overlap, noise, low, want };
        // switch only when the same answer comes 3 times in a row (6 s): no flapping
        if (want == candidateMode) ++candidateCount; else { candidateMode = want; candidateCount = 1; }
        if (candidateCount >= 3) { levelMode = want; modeKnown = true; }
    }

    /** Long-term part of the gain (only with a MANUAL target: brings the track's
        average to it; with AUTO the unity trim keeps the average). */
    double longGain (const Settings& s, double target) const noexcept
    {
        return (! s.targetAuto && hasRef) ? target - reference : 0.0;
    }

    // ------------------------------------------------ K-weighting (ITU-R BS.1770)
    struct Biquad { double b0, b1, b2, a1, a2; };
    struct KState { double x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, z1 = 0, z2 = 0; };

    void setupKWeighting()
    {
        const double pi = 3.14159265358979323846;
        {   // high shelf (+4 dB above ~1.7 kHz)
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            kShelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                       2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
        {   // high pass (~38 Hz)
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            kHigh = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
        }
    }

    double kWeight (size_t c, float in) noexcept
    {
        auto& st = kState[c];
        const double x = in;
        const double y = kShelf.b0 * x + kShelf.b1 * st.x1 + kShelf.b2 * st.x2 - kShelf.a1 * st.y1 - kShelf.a2 * st.y2;
        st.x2 = st.x1; st.x1 = x; st.y2 = st.y1; st.y1 = y;
        const double z = kHigh.b0 * y + kHigh.b1 * st.u1 + kHigh.b2 * st.u2 - kHigh.a1 * st.z1 - kHigh.a2 * st.z2;
        st.u2 = st.u1; st.u1 = y; st.z2 = st.z1; st.z1 = z;
        return z;
    }

    // --------------------------------------------------- limiter window min (O(1))
    void pushNeed (float v)
    {
        const int cap = (int) dqVal.size();
        while (dqTail != dqHead && dqVal[(size_t) ((dqTail - 1 + cap) % cap)] >= v)
            dqTail = (dqTail - 1 + cap) % cap;
        dqVal[(size_t) dqTail] = v;
        dqIdx[(size_t) dqTail] = sampleCounter;
        dqTail = (dqTail + 1) % cap;
        while (dqIdx[(size_t) dqHead] <= sampleCounter - (long long) lookahead - 1)
            dqHead = (dqHead + 1) % cap;
    }
    double windowMin() const { return dqVal[(size_t) dqHead]; }

    static float powToDb (double p) noexcept
    {
        return p > 1.0e-15 ? (float) (10.0 * std::log10 (p) + 3.0103) : -150.0f;   // AES17
    }
    static void capWeights (double& sum, double& count) noexcept
    {
        if (count > kCap) { sum *= kCap / count; count = kCap; }
    }
    static double dbToPow (double db) noexcept { return std::pow (10.0, db / 10.0); }
    static void atomicMax (std::atomic<float>& a, float v) noexcept
    {
        float cur = a.load();
        while (v > cur && ! a.compare_exchange_weak (cur, v)) {}
    }

    // ---------------------------------------------------------------- members
    static constexpr double kRideLookahead = 0.25;     // seconds
    static constexpr int kPowHist = 25;                // 250 ms of 10 ms blocks
    static constexpr double kCap = 18000.0;            // 3 min of 10 ms blocks, then sliding
    static constexpr int kRms = 30, kLevels = 800, kAnaHist = 6, kAnaMin = 500, kAnaMax = 1500;

    double fs = 44100.0;
    int channels = 2, subLen = 441, lookahead = 66, delayLen = 67;
    long long sampleCounter = 0;

    std::array<std::vector<float>, 2> delay, limDelay;
    int delayPos = 0, limPos = 0;
    std::vector<float> dqVal;
    std::vector<long long> dqIdx;
    int dqHead = 0, dqTail = 0;
    double limGain = 1.0, limAttack = 0.1, limRelease = 0.001;
    bool limitingFlag = false;

    std::array<std::array<double, kRms>, 2> rmsRingIn {}, rmsRingOut {};
    int rmsPos = 0, rmsFilled = 0, subPos = 0;
    std::array<double, 2> accIn { 0, 0 }, accOut { 0, 0 };
    std::array<float, 2> pkIn { 0, 0 }, pkOut { 0, 0 };

    std::array<float, kLevels> levelRing {}, scratch {};
    int levelPos = 0, levelCount = 0, percentileTick = 0;
    double autoThr = -50.0;
    float noiseFloor = -150.0f;

    // reference
    bool analyzing = true;          // a new instance analyzes by itself
    bool locked = false, hasRef = false;
    double reference = -150.0, anaSum = 0.0, refSum = 0.0, refCount = 0.0;
    int anaCount = 0;
    std::array<float, kAnaHist> anaHist {};
    int anaHistPos = 0, anaHistCount = 0;
    float progressShown = 0.0f;

    // perceived-loudness leveling
    static constexpr int kRing = 64;
    Biquad kShelf {}, kHigh {};
    std::array<KState, 2> kState {};
    std::array<double, 2> accW { 0, 0 }, accD { 0, 0 }, xPrev { 0, 0 };
    std::array<double, kRing> wRing {}, gRing {}, dRing {};
    long long blk = 0, lastOnset = -100, pendingOnset = -1;
    static constexpr int kContinuous = 0, kEvent = 1, kDrums = 2, kSlow = 3;
    static constexpr int kEvBlocks = 8;                 // a note's level = its first 80 ms
    int levelMode = kContinuous;
    double evSum = 0.0, evCount = 0.0, tailPow = 0.0, dropFrom = 0.0, noiseAcc = 0.0, lowW = 0.0, lowU = 0.0;
    long long dropAt = -1, noteStart = 0, onsetIdx = 0, activeBlocks = 0;
    int noiseN = 0, classifyTick = 0, candidateMode = -1, candidateCount = 0;
    bool modeKnown = true;
    std::atomic<int> pendingMode { -1 };
    Feature featDrop, featOverlap;
    std::array<long long, 512> onsetTimes {};
    int winHalf = 10, smoothHalf = 8;
    double gRawLast = 0.0, wSum = 0.0, uSum = 0.0, wCount = 0.0, wOffDb = 0.0;

    // ride
    int styleIndex = -1;
    double detTau = 0.8, gainTau = 0.6, slewDbPerSec = 12.0;
    double detPow = 0.0, varMean = -30.0, varVar = 9.0;
    double gStar = 0.0, gRide = 0.0, gBlock = 0.0, gSample = 0.0;
    double trimApplied = 0.0, trim = 0.0, pinLT = 0.0, poutLT = 0.0, trimCount = 0.0, trimN = 0.0, pinD = 0.0, poutD = 0.0, dCount = 0.0;
    double pkEnvDb = -150.0, lastMaxBoost = 60.0;
    std::array<double, kPowHist> powHist {};
    std::array<char, kPowHist> actHist {};
    int powHistPos = 0;
    double gainSmooth = 0.01, wet = 1.0, wetCoef = 0.001;
    bool gatedNow = true;

    std::atomic<bool> cmdAnalyze { false }, cmdCancel { false }, cmdRestore { false };
    std::atomic<float> pendingRefDb { -150.f };
    std::atomic<bool> pendingRefLocked { false };
    std::atomic<float> pendingRefWeight { 1500.f };

    Settings lastSettings;
};

} // namespace uf
