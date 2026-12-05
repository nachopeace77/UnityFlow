#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

/**
    UnityFlowEngine
    ----------------
    Transparent automatic gain-staging engine.

    1. A side-chain detector measures the programme level (plain RMS or
       ITU-R BS.1770 K-weighted loudness) with a smooth, asymmetric
       integrator (rises faster than it falls, to protect headroom).
    2. The gain needed to bring that level to the target is computed and
       clamped to +/- range.  Below the gate threshold the gain is held,
       so silence and noise floors are never pumped up.
    3. The applied gain glides towards that value with slow, musical
       time-constants, so it behaves like a hand-ridden trim, not a
       compressor.
    4. Output trim and bypass are smoothed to avoid clicks.

    Zero latency, no look-ahead, no allocation in process().
*/
class UnityFlowEngine
{
public:
    struct Params
    {
        float targetDb  = -18.0f;  // desired operating level
        float rangeDb   = 12.0f;   // max correction (+/-)
        float gateDb    = -50.0f;  // below this the gain is held
        float outputDb  = 0.0f;    // post trim
        int   speed     = 1;       // 0 slow, 1 medium, 2 fast
        int   mode      = 0;       // 0 RMS, 1 LUFS (K-weighted)
        bool  freeze    = false;   // hold current gain
        bool  bypass    = false;
    };

    void prepare (double sampleRate, int numChannels)
    {
        fs = sampleRate > 0.0 ? sampleRate : 44100.0;
        filters.assign ((size_t) std::max (2, numChannels), KFilter{});
        designKWeighting();
        reset();
    }

    void reset()
    {
        for (auto& f : filters)
            f.reset();

        meanSquare     = 0.0;
        shortMs        = 0.0;
        levelDb        = -120.0f;
        targetGainDb   = 0.0f;
        gainDb         = 0.0f;
        outDbSmoothed  = lastParams.outputDb;
        wet            = lastParams.bypass ? 0.0f : 1.0f;
        gated          = true;
        counter        = 0;
    }

    void process (float* const* channels, int numChannels, int numSamples, const Params& p)
    {
        lastParams = p;
        numChannels = std::min (numChannels, (int) filters.size());

        if (numChannels <= 0 || numSamples <= 0)
            return;

        updateCoefficients (p.speed);

        const bool   kMode     = (p.mode == 1);
        const float  range     = std::max (0.0f, p.rangeDb);
        const double invCh     = 1.0 / (double) numChannels;
        const float  wetTarget = p.bypass ? 0.0f : 1.0f;

        float lastAppliedDb = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            // ---------- detector ----------
            double power = 0.0;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                double x = (double) channels[ch][i];

                if (kMode)
                    x = filters[(size_t) ch].process (x);

                power += x * x;
            }

            power *= invCh;

            // stage 1: unbiased short-term mean power (~100 ms)
            shortMs += preCoeff * (power - shortMs);

            // stage 2: programme integrator, rises faster than it falls
            const double c = shortMs > meanSquare ? detAttack : detRelease;
            meanSquare += c * (shortMs - meanSquare);

            // ---------- gain computer (every 16 samples) ----------
            if (++counter >= 16)
            {
                counter = 0;

                // LUFS: stereo-sum convention (mono treated as dual-mono)
                const double ms = kMode ? meanSquare * 2.0 : meanSquare;
                levelDb = (float) (10.0 * std::log10 (ms + 1.0e-12) + (kMode ? -0.691 : 0.0));

                gated = levelDb < p.gateDb;

                if (! p.freeze && ! gated)
                    targetGainDb = p.targetDb - levelDb;

                targetGainDb = std::clamp (targetGainDb, -range, range);
            }

            // ---------- gain smoothing ----------
            const float gc = targetGainDb < gainDb ? gainDown : gainUp;
            gainDb        += gc * (targetGainDb - gainDb);
            outDbSmoothed += trimCoeff * (p.outputDb - outDbSmoothed);
            wet           += trimCoeff * (wetTarget - wet);

            const float g        = dbToGain (gainDb + outDbSmoothed);
            const float applied  = 1.0f + wet * (g - 1.0f);

            for (int ch = 0; ch < numChannels; ++ch)
                channels[ch][i] *= applied;

            if (i == numSamples - 1)
                lastAppliedDb = 20.0f * std::log10 (std::max (applied, 1.0e-6f));
        }

        appliedDb = lastAppliedDb;
    }

    // ---- metering (read after process) ----
    float getInputLevelDb() const noexcept   { return levelDb; }
    float getGainDb() const noexcept         { return gainDb; }
    float getAppliedDb() const noexcept      { return appliedDb; }
    bool  isGated() const noexcept           { return gated; }

private:
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void reset() noexcept { z1 = z2 = 0.0; }
    };

    struct KFilter
    {
        Biquad shelf, highpass;
        inline double process (double x) noexcept { return highpass.process (shelf.process (x)); }
        void reset() noexcept { shelf.reset(); highpass.reset(); }
    };

    static inline float dbToGain (float db) noexcept
    {
        return std::exp (db * 0.11512925464970229f); // ln(10)/20
    }

    float coeffFor (double seconds) const
    {
        return (float) (1.0 - std::exp (-1.0 / (seconds * fs)));
    }

    void updateCoefficients (int speed)
    {
        speed = std::clamp (speed, 0, 2);

        if (speed == currentSpeed)
            return;

        currentSpeed = speed;

        //                         slow   medium  fast
        static const double det[]  { 3.0,  1.2,    0.35 };
        static const double gain[] { 2.5,  1.0,    0.30 };

        detRelease = (double) coeffFor (det[speed]);
        detAttack  = (double) coeffFor (det[speed] * 0.3);
        gainUp     = coeffFor (gain[speed]);
        gainDown   = coeffFor (gain[speed] * 0.4);
        trimCoeff  = coeffFor (0.03);
        preCoeff   = (double) coeffFor (0.1);
    }

    // ITU-R BS.1770-4 K-weighting, re-derived for any sample rate
    void designKWeighting()
    {
        const double pi = 3.14159265358979323846;

        Biquad shelf;
        {
            const double f0 = 1681.974450955533;
            const double G  = 3.999843853973347;
            const double Q  = 0.7071752369554196;
            const double K  = std::tan (pi * f0 / fs);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;

            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }

        Biquad hp;
        {
            const double f0 = 38.13547087602444;
            const double Q  = 0.5003270373238773;
            const double K  = std::tan (pi * f0 / fs);
            const double a0 = 1.0 + K / Q + K * K;

            hp.b0 = 1.0;
            hp.b1 = -2.0;
            hp.b2 = 1.0;
            hp.a1 = 2.0 * (K * K - 1.0) / a0;
            hp.a2 = (1.0 - K / Q + K * K) / a0;
        }

        for (auto& f : filters)
        {
            f.shelf    = shelf;
            f.highpass = hp;
        }

        currentSpeed = -1; // force coefficient refresh for new sample rate
    }

    double fs = 44100.0;
    std::vector<KFilter> filters;

    double meanSquare = 0.0;
    double shortMs = 0.0;
    double preCoeff = 0.0;
    double detAttack = 0.0, detRelease = 0.0;
    float  gainUp = 0.0f, gainDown = 0.0f, trimCoeff = 0.0f;
    int    currentSpeed = -1;

    float levelDb = -120.0f;
    float targetGainDb = 0.0f;
    float gainDb = 0.0f;
    float appliedDb = 0.0f;
    float outDbSmoothed = 0.0f;
    float wet = 1.0f;
    bool  gated = true;
    int   counter = 0;

    Params lastParams;
};
