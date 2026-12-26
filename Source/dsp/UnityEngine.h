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
//  * Adaptive response, slew-limited musical gain moves.
//  * Decay guard: while a sound dies away (notes' tails, reverbs, phrase ends) the gain
//    is never raised, so fades stay natural and nothing "pumps" up at the end of notes.
//  * AUTO style: while analysing, it recognises drums, bass/808 or melodic sounds and
//    voices (low-end share and how fast notes drop after their attack) and picks the
//    response that sounds natural for them.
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
    int   style      = 1;      // 0 fast, 1 medium, 2 slow, 3 gentle, 4 AUTO (detects the sound)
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
    std::atomic<int>   responseIndex { 1 };          // 0 fast .. 3 gentle (effective)
    std::atomic<int>   autoClass { -1 };             // AUTO: -1 listening, 0 melodic/voice, 1 bass/808, 2 drums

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
        lowCoef = 1.0 - std::exp (-2.0 * 3.14159265358979 * 150.0 / fs);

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
        recentMax = -150.0; sinceEntry = 0; gatedRun = 0; jumpRun = 0; cameFromSilence = false; holdCeiling = 100.0;
        lowState = accMono = accLow = 0.0;
        resetFeatures();
    }

    // ------------------------------------------------------------- UI commands
    /** Start (or restart) the automatic analysis. Thread-safe. */
    void requestAnalyze() noexcept       { cmdAnalyze.store (true); }
    /** Cancel a running analysis without changing the reference. */
    void cancelAnalyze() noexcept        { cmdCancel.store (true); }
    /** Restore a saved reference (from the session). Thread-safe. */
    void restoreReference (float db, bool isLocked, float weight = 1500.0f) noexcept
    {
        pendingRefWeight.store (weight);
        pendingRefDb.store (db);
        pendingRefLocked.store (isLocked);
        cmdRestore.store (true);
    }

    /** Restore the kind of sound AUTO detected (from the session). Thread-safe. */
    void restoreClass (int cls) noexcept { pendingClass.store (cls); cmdClass.store (true); }
    int getAutoClass() const noexcept { return autoClassNow; }

    Readings readings;

    // ---------------------------------------------------------------- process
    void process (float* const* ch, int numCh, int numSamples, const Settings& s)
    {
        lastSettings = s;
        numCh = std::clamp (numCh, 1, channels);
        if (numSamples <= 0)
            return;

        handleCommands();
        // AUTO (style 4) never snaps to one of the four fixed presets below: it owns
        // detTau/gainTau/slewDbPerSec directly, eased continuously in updateAutoResponse().
        // The presets stay exactly as they are for anyone who picks one by hand.
        if (s.style == 4) styleIndex = 4;
        else               setupStyle (s.style);

        const float ceilLin = 0.96605f;            // -0.3 dBFS
        const double wetTarget = s.bypass ? 0.0 : 1.0;

        for (int i = 0; i < numSamples; ++i)
        {
            // ---------------- input analysis
            float x[2] = { ch[0][i], numCh > 1 ? ch[1][i] : ch[0][i] };
            {
                const double mono = 0.5 * ((double) x[0] + (double) x[1]);
                lowState += lowCoef * (mono - lowState);                 // 150 Hz low band
                accMono += mono * mono; accLow += lowState * lowState;
            }
            for (int c = 0; c < numCh; ++c)
            {
                accIn[(size_t) c] += (double) x[c] * x[c];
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

        // ---- AUTO: what kind of sound is this, right now? Runs continuously for as
        //      long as AUTO is selected — never locks into a fixed answer, never
        //      hands the track a "preset": the response it rides is recalculated
        //      from what is actually playing, a little at a time, for as long as
        //      the track plays (see updateAutoResponse()).
        {
            const double pM = accMono / subLen, pL = accLow / subLen;
            accMono = accLow = 0.0;
            if (s.style == 4)
            {
                collectFeatures (pM, pL, active);
                updateAutoResponse (active, pM, pL);
            }
        }

        // ---- reference learning
        refFallingFast = false;   // only the adaptive (unlocked) branch below can set this true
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
                    refPow = anaSum / anaCount;     // seeds the ongoing adaptive reference below, if it stays unlocked
                    shortPow = refPow; fastPow = refPow;
                    hasRef = true; analyzing = false;
                    // A brand new instance analyzes itself automatically (analyzing = true from
                    // construction, with no button ever pressed) -- that first pass should settle
                    // on a sensible starting level and then keep adapting per section (below),
                    // not freeze there for the rest of the file just because *an* analysis ran.
                    // Only an analysis the user actually asked for (the ANALYZE / RE-ANALYZE
                    // button -- requestAnalyze(), see userRequestedAnalysis) should truly lock the
                    // reference and stop it moving again, matching what LOCKED/FIJADO promises.
                    locked = userRequestedAnalysis;
                    // AUTO keeps listening and adjusting on its own (updateAutoResponse()); nothing to "decide" here now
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
        else if (active && ! locked)
        {
            // First ~1.5 s: plain cumulative average, exactly as before -- this just
            // gives AUTO a sane starting point before anything adaptive kicks in.
            if (refCount <= 150.0)
            {
                refSum += pIn; refCount += 1.0;
                if (refCount > 150.0) { refPow = refSum / refCount; shortPow = refPow; fastPow = refPow; reference = powToDb (refPow); hasRef = true; }
            }
            else
            {
                // From here on the reference used to keep integrating forever (capped at a
                // 3-minute memory, capWeights/kCap) -- in effect the whole song's own average
                // for anything shorter than that. Every section, however long a producer
                // deliberately held it quieter or louder on purpose (strings dropping back for
                // a verse, say), was measured against -- and pulled toward -- that one
                // song-wide number, fighting the arrangement instead of respecting it.
                //
                // Track it instead with its own short memory, and let it fall toward a newly
                // sustained QUIETER passage noticeably faster than it climbs toward a louder
                // one. That asymmetry is deliberate: the complaint this fixes is specifically
                // AUTO continuing to boost a passage a producer deliberately held back (a
                // string part dropped for a verse, say) -- once that passage has clearly
                // settled in as the new normal, AUTO should stop pushing it up and just even
                // out the notes inside it. A loud passage, on the other hand, should still get
                // substantially leveled down rather than being adopted as the new normal right
                // away, so it keeps most of the benefit the chorus/verse tests below check for.
                // Decide "louder or quieter than normal right now" from a ~2 s linear-power
                // average (shortPow), not the raw 10 ms block -- a single syllable or note
                // dipping below refPow is not a new section, and reacting to every one of those
                // was fast enough to disturb ordinary phrase-to-phrase variance (confirmed by the
                // "Rap" test, which has no deliberate sections at all). This must stay in the same
                // (linear-power) domain as refPow: comparing it against an average taken in the dB
                // domain (as the detector's own varMean is) is systematically biased -- the mean of
                // several dB values sits below the dB of their mean power even in a perfectly
                // steady passage, so that comparison reads "quieter" almost all the time.
                const double raShort = 1.0 - std::exp (-0.01 / 2.0);
                shortPow += raShort * (pIn - shortPow);
                fastPow += (1.0 - std::exp (-0.01 / 0.5)) * (pIn - fastPow);
                const bool quieterNow = shortPow < refPow;
                // Tested on real material (string loops with deliberately quieter and louder
                // sections): a slow climb (it used to be 20 s) left every louder section that
                // follows a quiet one squashed by 5-9 dB for many seconds -- a "radical" level
                // change of its own. Follow sections at the same pace both ways, and when the
                // last half second is clearly (> 3 dB) above the reference, a new, louder
                // section has started: catch up with it within about a second.
                // ...but only once it has stayed that loud for 1.5 s: a swell or a burst of a
                // second or so (REIGN at 0:27, say) is something to level, not a new section.
                jumpRun = (! quieterNow && fastPow > refPow * kRefJumpRatio) ? jumpRun + 1 : 0;
                const bool jumpUp = jumpRun > kRefJumpHold;
                const double tau = quieterNow ? kRefTauDown : (jumpUp ? kRefTauJump : kRefTauUp);
                const double ra = 1.0 - std::exp (-0.01 / tau);
                // A sound dying away (note tails, reverb, the end of a phrase -- its level well
                // under what it just was, see the decay guard below) is not a new, quieter
                // section: letting the reference sink with every fade-out dragged it 10-15 dB
                // down, and the next phrase was then cut hard to match. Hold it during tails.
                const bool tail = levelDb < recentMax - kGuardDrop;
                if (! (tail && quieterNow))
                    refPow += ra * (pIn - refPow);
                reference = powToDb (refPow);
                refCount = std::min (refCount + 1.0, kRefMemory);   // kept only as saved "weight" metadata
                // The reference is still actively chasing a newly quieter passage down -- hold
                // the gain from rising for this too (see decay guard below), not just while the
                // raw level itself is decaying. Otherwise, once the ordinary decay guard releases
                // (which only watches the last couple of seconds of raw level, much faster than
                // the reference's own few-second fall), gain can snap up to chase a target that
                // hasn't finished settling yet -- a brief, unwanted boost right after a loud
                // section ends, which is exactly the "overshoot" this whole fix exists to remove.
                // (only matters when the reference IS the target: a manual target ignores it)
                refFallingFast = s.targetAuto && quieterNow && (reference - powToDb (shortPow) > 0.5);
            }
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

        // ---- level detector with adaptive response
        if (active)
        {
            const double va = 0.01 / 4.0;                    // ~4 s variability estimate
            varMean += va * (levelDb - varMean);
            const double dev = levelDb - varMean;
            varVar += va * (dev * dev - varVar);
        }
        const double stdDb = std::sqrt (std::max (0.0, varVar));
        const double adapt = std::clamp (1.25 - 0.05 * stdDb, 0.6, 1.25);
        int respIdx = styleIndex;
        if (styleIndex == 1) respIdx = adapt < 0.8 ? 0 : (adapt > 1.15 ? 2 : 1);
        readings.responseIndex.store (respIdx);

        // detector: frozen during silences (it must not "forget" the level and read the next
        // entry as quiet), and re-seeded from the real level once a new entry has been heard
        sinceEntry = active ? std::min (sinceEntry + 1, 1000) : 0;
        const double detA = 1.0 - std::exp (-0.01 / (detTau * adapt));
        if (detPow <= 0.0) detPow = p300;
        if (sinceEntry == kEntryBlocks && p300 > detPow) detPow = p300;
        // A phrase that starts after more than a second of real silence, already 6 dB or more
        // above the reference, is a new section (the strings coming back in full after a quiet
        // passage and a break): adopt its level at once instead of cutting it for the couple of
        // seconds the reference would need to climb there.
        if (! active && gatedRun > kSilenceBlocks) cameFromSilence = true;
        if (sinceEntry == kEntryBlocks)
        {
            if (cameFromSilence && s.targetAuto && ! locked && ! analyzing && hasRef && refCount > 150.0
                && p300 > refPow * 4.0)
            {
                refPow = shortPow = fastPow = p300;
                reference = powToDb (refPow);
            }
            cameFromSilence = false;
        }
        // the detector reacts twice as fast to a RISE in level, so a swell is caught (and cut)
        // while it is happening instead of after its peak has already gone by
        if (active)
        {
            const double dA = p300 > detPow ? 1.0 - std::exp (-0.01 / (detTau * adapt * kCutFaster)) : detA;
            detPow += dA * (p300 - detPow);
        }
        const double detDb = powToDb (detPow);

        // ---- decay guard: while a sound is dying away (its level is well under what it just
        //      was), the gain is held: tails, reverbs and phrase ends keep their natural fade
        //      and nothing pumps up. A part that STAYS quieter is raised once the recent
        //      maximum (falling 3 dB/s) has come down to it.
        recentMax = std::max (active ? (double) levelDb : -150.0, recentMax - kGuardRelease * 0.01);
        const bool decaying = active && (levelDb < recentMax - kGuardDrop || refFallingFast);
        const bool entering = active && sinceEntry < kEntryBlocks;   // the 300 ms RMS is still filling

        // ---- desired correction (held while gated)
        if (active && haveTarget)
        {
            double g = target - detDb;
            const double db = styleIndex == 3 ? 0.75 : 0.25;  // soft dead band (gentle keeps a wide one)
            g = std::abs (g) < db ? 0.0 : g - std::copysign (db, g);
            g = std::clamp (g, (double) -s.rangeDb, (double) s.rangeDb);
            if (entering && g > gRide) g = gRide;   // just entering: hold briefly, never raise
            // While decaying (or while the reference is still chasing a newly quieter passage
            // down), gain must not rise -- but once that gate lifts, it should not be able to
            // snap straight up to whatever is currently wanted either: a single louder note
            // right after the transition (recentMax briefly catching back up, or the reference
            // finishing its own fall) used to be enough to release the hold in one block and let
            // gain leap to a not-yet-settled target, where it would then get stuck (this hold
            // only ever blocks a further rise, it never pulls gain back down once it is up).
            // Track the ceiling instead of the raw flag: it clamps to gRide while held (so it
            // falls with gRide, never lets it rise), and once released it relaxes back up at the
            // same rate the decay guard itself uses (kGuardRelease), so the gain eases back up
            // rather than jumping.
            if (decaying) holdCeiling = gRide;
            else holdCeiling = std::min (holdCeiling + kGuardRelease * 0.01, 100.0);
            g = std::min (g, holdCeiling);
            gStar = g;
        }
        else if (! haveTarget)
            gStar = 0.0;

        // ---- real silence (gated for more than 1 s): ease the correction back to unity.
        //      Nobody hears gain move while nothing is playing, and with a per-section
        //      reference the neutral point is 0 dB. Without this, the correction of the
        //      last note before a pause (often a cut on a loud hit) was frozen through the
        //      silence and the next phrase started squashed by it.
        gatedRun = active ? 0 : std::min (gatedRun + 1, 1000000);
        if (! active && gatedRun > kSilenceBlocks && haveTarget && s.targetAuto)   // unity mode only: a manual target is a deliberate level
        {
            const double rr = 1.0 - std::exp (-0.01 / kSilenceRelax);
            gStar += rr * (0.0 - gStar);
            gRide += rr * (0.0 - gRide);
            // ...and the long-term unity trim too. Cutting a loud hit makes the trim build up a
            // matching boost (output must equal input on average); left alone in a silence, that
            // boost was all that remained of the gain, so the gain climbed through the pause and the
            // next entry started several dB up -- +3 to +5 dB on a looped bell, tested on the real
            // session audio. The neutral point after a real silence is 0 dB, trim included.
            trim += rr * (0.0 - trim);
            holdCeiling = std::max (holdCeiling, gRide);
        }

        // ---- smooth + slew-limit the correction
        // cuts move twice as fast as boosts: loud swells get controlled, quiet notes are
        // never yanked up in a hurry
        const double ga = 1.0 - std::exp (-0.01 / (gainTau * adapt * (gStar < gRide ? kCutFaster : 1.0)));
        double next = gRide + ga * (gStar - gRide);
        const double up = slewDbPerSec * 0.01, down = up * 1.3 / kCutFaster;
        next = std::clamp (next, gRide - down, gRide + up);
        gRide = next;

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
                // This used to run on the same 3-minute memory as kCap -- which fought the
                // reference fix above just as hard as the old reference did: cut a 40 s
                // chorus down by 5 dB to respect the producer's own mix, and this loop would
                // spend the *next* couple of minutes quietly adding gain back to the verses
                // around it, to force the long-term output average back to matching input
                // again. Give it the same short, section-sized memory (kRefMemory) as the
                // reference instead, so it only ever corrects the engine's own small residual
                // drift (slew limiting, the dead band, the decay guard) over the last ~20 s,
                // not the large, deliberate level differences between sections that the
                // reference fix is specifically meant to leave alone.
                pinLT += pInAligned; poutLT += pOut / dbToPow (trimApplied); trimN += 1.0;
                if (trimN > kRefMemory) { const double k = kRefMemory / trimN; pinLT *= k; poutLT *= k; trimN = kRefMemory; }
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

        // final smoothing: never faster than 60 dB/s. The peak guard sees peaks 250 ms ahead,
        // so a guard cut still lands before the peak (the -0.3 dBFS limiter catches the rest)
        gBlock = std::clamp (gApplied, gBlock - 0.6, gBlock + 0.6);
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
        if (cmdRestore.exchange (false))
        {
            reference = pendingRefDb.load();
            locked = pendingRefLocked.load();
            hasRef = locked;
            refCount = locked ? std::max (1.0, (double) pendingRefWeight.load()) : 0.0;
            refSum = locked ? std::pow (10.0, (reference - 3.0103) / 10.0) * refCount : 0.0;
            refPow = locked ? std::pow (10.0, (reference - 3.0103) / 10.0) : 0.0;
            shortPow = refPow; fastPow = refPow;
            if (locked) userRequestedAnalysis = true;   // a saved, locked reference was a deliberate ANALYZE
            analyzing = false;
            progressShown = locked ? 1.0f : 0.0f;
        }
        if (cmdCancel.exchange (false))
        {
            analyzing = false;
            progressShown = 0.0f;
        }
        if (cmdClass.exchange (false))
        {
            autoClassNow = std::clamp (pendingClass.load(), -1, 2);
            readings.autoClass.store (autoClassNow);
            // a reopened project: seed the continuous engine from the saved label so it
            // starts near the right response at once, instead of a few seconds of a
            // neutral guess — it still keeps listening and drifting from there on.
            if (autoClassNow == 1)      { emaLow = 0.85; targetDetTau = kBassDet; targetGainTau = kBassGain; targetSlew = kBassSlew; }
            else if (autoClassNow == 2) { emaLow = 0.30; targetDetTau = kDrumDet; targetGainTau = kDrumGain; targetSlew = kDrumSlew; }
            else if (autoClassNow == 0) { emaLow = 0.15; targetDetTau = kMelDet;  targetGainTau = kMelGain;  targetSlew = kMelSlew; }
            if (autoClassNow >= 0) { detTau = targetDetTau; gainTau = targetGainTau; slewDbPerSec = targetSlew; }
        }
        if (cmdAnalyze.exchange (false))
        {
            resetFeatures();
            analyzing = true;
            locked = false;
            userRequestedAnalysis = true;   // ANALYZE/RE-ANALYZE was actually pressed: this one really locks
            anaSum = 0.0; anaCount = 0; refSum = 0.0; refCount = 0.0; refPow = 0.0; shortPow = 0.0; fastPow = 0.0;
            pinLT = poutLT = trimCount = trimN = 0.0;
            anaHist.fill (0.f); anaHistPos = 0; anaHistCount = 0;
            progressShown = 0.0f;
        }
    }

    void setupStyle (int style)
    {
        style = std::clamp (style, 0, 3);
        if (style == styleIndex) return;
        styleIndex = style;
        // fast and medium follow note-to-note changes (a 300 ms RMS evened out in ~0.1 s);
        // slow is for sustained sounds, gentle only rides the long-term level (drums)
        //                     fast  medium slow  gentle
        static constexpr double det[]  { 0.06, 0.12, 0.4,  1.6 };
        static constexpr double gain[] { 0.06, 0.10, 0.35, 1.0 };
        static constexpr double slew[] { 45.0, 35.0, 20.0, 4.0 };
        detTau = det[style]; gainTau = gain[style]; slewDbPerSec = slew[style];
    }

    // --------------------------------------------------- AUTO: sound features
    void resetFeatures()
    {
        featN = 0.0;
        emaLow = 0.2;
        targetDetTau = kMelDet; targetGainTau = kMelGain; targetSlew = kMelSlew;
        s3Ring.fill (0.0); monoRing.fill (0.0);
        featBlk = 0; lastOnset = -100; nPending = 0; nDrops = 0;
    }

    void collectFeatures (double pM, double pL, bool active)
    {
        const long long k = featBlk++;
        auto at = [] (long long i) { return (size_t) (i & 31); };
        monoRing[at (k)] = pM;
        const double s3 = pM + monoRing[at (k - 1)] + monoRing[at (k - 2)];   // 30 ms
        s3Ring[at (k)] = s3;

        // attacks: the last 30 ms are 6 dB over the quietest 30 ms just before
        if (active && k >= 10 && k - lastOnset >= 6 && nPending < (int) pending.size())
        {
            double prevMin = 1e30;
            for (int j = 3; j <= 8; ++j) prevMin = std::min (prevMin, s3Ring[at (k - j)]);
            if (s3 > 4.0 * prevMin && s3 > 1e-10) { pending[(size_t) nPending++] = k; lastOnset = k; }
        }
        // how far each note has dropped 180 ms after its attack (only while the track is still
        // sounding: a syllable that ends in a pause is not a drum hit)
        for (int i = 0; i < nPending; )
        {
            if (k - pending[(size_t) i] >= 20 && ! active)
                pending[(size_t) i] = pending[(size_t) --nPending];
            else if (k - pending[(size_t) i] >= 20)
            {
                const double a = s3Ring[at (pending[(size_t) i] + 2)], b = s3Ring[at (k)];
                const double m = s3Ring[at (pending[(size_t) i] + 11)];          // 90 ms after the attack
                // a drum hit falls steadily: count the 180 ms drop only if it is already falling at 90 ms
                // (a syllable rising again into its next vowel is not a hit)
                const double d180 = 10.0 * std::log10 ((a + 1e-20) / (b + 1e-20));
                const double d90  = 10.0 * std::log10 ((a + 1e-20) / (m + 1e-20));
                drops[(size_t) (nDrops % (int) drops.size())] = d90 >= 2.0 ? d180 : std::min (d180, d90);
                ++nDrops;
                pending[(size_t) i] = pending[(size_t) --nPending];
            }
            else ++i;
        }
    }

    // Continuous AUTO engine. No "class" is ever chosen and then locked to a fixed
    // table: every ~10 ms this reads how much of the sound sits in the lows (a
    // slow, always-adapting average, not a one-off measurement) and how its
    // recent attacks behave (do they die away at once, like a drum, or ring on,
    // like a bowed note?), and turns those two continuous readings directly into
    // the response the gain rides — blended, never switched. A held, sustained
    // sound (bowed strings, pads, long vowels) is additionally eased further so
    // it never "breathes" with the music the way a plucked or rhythmic line can.
    // The old 0/1/2 class label is kept only so the interface can show a name
    // ("bajo", "tambor", "melódico") for what the engine is currently leaning
    // towards — it has no effect on the sound.
    void updateAutoResponse (bool active, double pM, double pL)
    {
        if (active)
        {
            const double a = 1.0 - std::exp (-0.01 / 4.0);           // ~4 s: follows the mix, not each note
            const double share = std::clamp (pL / std::max (pM, 1e-20), 0.0, 1.0);
            emaLow += a * (share - emaLow);
            featN = std::min (featN + 1.0, 1.0e7);                   // warm-up / "have we listened enough" gate
        }

        double drop = 0.0;
        const int n = std::min (nDrops, (int) drops.size());
        if (n > 0)
        {
            std::array<double, 64> tmp {};
            std::copy (drops.begin(), drops.begin() + n, tmp.begin());
            std::nth_element (tmp.begin(), tmp.begin() + n / 2, tmp.begin() + n);
            drop = tmp[(size_t) (n / 2)];
        }
        lastDrop = drop; lastLow = emaLow;

        // continuous weights (0..1), smooth ramps instead of hard thresholds — a sound
        // can sit "a bit bass-y, a bit sustained" at once; nothing here ever picks one
        // bucket and discards the rest.
        const double bassW = smoothstep (emaLow, 0.40, 0.75);
        const double hitty = smoothstep (drop, 6.0, 14.0) * smoothstep ((double) n, 2.0, 6.0);
        const double drumW = hitty * (1.0 - bassW);
        const double sustainW = (1.0 - drumW) * (1.0 - bassW) * (1.0 - smoothstep ((double) n, 0.0, 4.0));
        const double melW = std::clamp (1.0 - bassW - drumW, 0.0, 1.0);

        targetDetTau  = melW * kMelDet  + bassW * kBassDet  + drumW * kDrumDet;
        targetGainTau = melW * kMelGain + bassW * kBassGain + drumW * kDrumGain;
        targetSlew    = melW * kMelSlew + bassW * kBassSlew + drumW * kDrumSlew;
        // a sustained, non-percussive sound (real violins and voices move this way) gets an
        // extra, independent push toward a gentler, slower-breathing response
        targetGainTau *= (1.0 + 0.8 * sustainW);
        targetSlew    /= (1.0 + 0.8 * sustainW);

        // ease the response itself towards that target over ~1.5 s: the ballistics never
        // jump from one fixed number to another, they drift, the same way the sound does
        const double ea = 1.0 - std::exp (-0.01 / 1.5);
        detTau       += ea * (targetDetTau  - detTau);
        gainTau      += ea * (targetGainTau - gainTau);
        slewDbPerSec += ea * (targetSlew    - slewDbPerSec);

        if (featN >= 200.0)                                          // only label once it has heard enough
        {
            const int cls = bassW >= melW && bassW >= drumW ? 1 : (drumW >= melW ? 2 : 0);
            autoClassNow = cls;
            readings.autoClass.store (cls);
        }
    }

    static double smoothstep (double x, double lo, double hi) noexcept
    {
        const double t = std::clamp ((x - lo) / std::max (hi - lo, 1e-9), 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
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
    static constexpr double kRefMemory = 2000.0;       // ~20 s of 10 ms blocks: saved "weight" cap for
                                                        // a restored reference -- separate from kCap,
                                                        // which stays 3 min for the unity-trim/delta loops
    static constexpr double kRefTauDown = 3.0;         // s: how fast the reference falls toward a newly
                                                        // sustained quieter passage (see "reference learning")
    static constexpr double kRefTauUp   = 3.0;         // s: how fast it climbs toward a louder one
    static constexpr double kRefTauJump = 0.7;         // s: ... when a clearly louder section has just started
    static constexpr double kRefJumpRatio = 2.0;       // linear power: > 3 dB over the reference = new section...
    static constexpr int kRefJumpHold = 150;            // ...once it has lasted 1.5 s (10 ms blocks)
    static constexpr double kCutFaster = 0.5;          // cuts (and the detector's attack) twice as fast as boosts
    static constexpr double kSilenceRelax = 0.5;       // s: gain eases back to unity during real silences...
    static constexpr int kSilenceBlocks = 100;          // ...longer than 1 s (shorter breaths keep the phrase's gain)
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
    bool userRequestedAnalysis = false;   // true only once requestAnalyze() (the ANALYZE/RE-ANALYZE
                                           // button) has actually been called -- see "reference learning"
    double reference = -150.0, anaSum = 0.0, refSum = 0.0, refCount = 0.0;
    bool refFallingFast = false;   // true while the reference is actively chasing a newly quieter
                                    // passage down (see "reference learning" and the decay guard)
    double shortPow = 0.0;   // ~2 s linear-power running average, used only to decide "louder or
                             // quieter than normal right now" for the reference below -- comparing
                             // it to refPow (both linear power) avoids the bias of comparing an
                             // average-of-dB-values against a dB-of-average-power, which are not
                             // the same number even in a perfectly steady passage (Jensen's gap)
    double fastPow = 0.0;   // ~0.5 s linear-power average: spots a new, louder section quickly
    double refPow = 0.0;    // linear-power running average backing `reference` once warmed up (see above)
    int anaCount = 0;
    std::array<float, kAnaHist> anaHist {};
    int anaHistPos = 0, anaHistCount = 0;
    float progressShown = 0.0f;

    // ride
    int styleIndex = -1;
    // decay guard
    static constexpr double kGuardRelease = 3.0, kGuardDrop = 3.0;   // dB/s, dB
    double recentMax = -150.0;
    double holdCeiling = 100.0;   // soft release ceiling for the decay guard -- see onSubBlock
    static constexpr int kEntryBlocks = 30;                          // 300 ms after a sound starts
    int sinceEntry = 0;
    int gatedRun = 0;                // 10 ms blocks of continuous silence
    int jumpRun = 0;                 // 10 ms blocks the level has stayed clearly above the reference
    bool cameFromSilence = false;    // the current entry followed more than 1 s of silence
    // AUTO: continuous anchors the live blend leans towards (not fixed presets —
    // see updateAutoResponse()). Manual styles 0-3 still read the table in setupStyle().
    static constexpr double kMelDet = 0.12, kMelGain = 0.10, kMelSlew = 35.0;
    static constexpr double kBassDet = 0.4, kBassGain = 0.35, kBassSlew = 20.0;
    static constexpr double kDrumDet = 1.6, kDrumGain = 1.0,  kDrumSlew = 4.0;
    double emaLow = 0.2;
    double targetDetTau = kMelDet, targetGainTau = kMelGain, targetSlew = kMelSlew;
    int autoClassNow = -1;
    std::atomic<int> pendingClass { -1 };
    std::atomic<bool> cmdClass { false };
    double lowCoef = 0.02, lowState = 0.0, accMono = 0.0, accLow = 0.0;
    double featN = 0.0, featAll = 0.0, featLow = 0.0;
    std::array<double, 32> s3Ring {}, monoRing {};
    std::array<long long, 16> pending {};
    std::array<double, 64> drops {};
    long long featBlk = 0, lastOnset = -100;
    int nPending = 0, nDrops = 0;
public:
    double lastDrop = 0.0, lastLow = 0.0;                            // test read-out
private:
    double detTau = kMelDet, gainTau = kMelGain, slewDbPerSec = kMelSlew;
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
