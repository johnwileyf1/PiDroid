// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
//
// TxLeveler -- the transmit audio chain that sits between the microphone and
// the AMBE vocoder:
//
//   raw mic -> input pad -> high-pass -> ALC (level matching) -> look-ahead
//   peak limiter -> vocoder
//
// It has no Qt or audio dependencies so it can be tested offline with
// synthetic signals (tests/test_tx_leveler.cpp).
//
// What each stage is for
//   input pad   a fixed -12 dB so the ALC has room to work either way
//   high-pass   removes key-up thumps, desk rumble and DC. They carry no
//               speech, but they cost the vocoder bits and show up as peaks.
//   ALC         steers the average speech level to the target (default
//               -20 dBFS RMS) whether the mic is hot or quiet. Same timing
//               as v3.0.2: about 12 ms to turn down, 250 ms to turn back up.
//   limiter     a 5 ms look-ahead peak limiter. It lowers the gain smoothly
//               just before a peak arrives, so no peak passes the ceiling
//               and nothing is chopped flat (the v3.0.2 hard clip). It costs
//               5 ms of delay.
//
// With hpf=false and limiter=false the chain is the v3.0.2 one: no filter and
// a hard clip at -1 dBFS. TxSession uses that for PIDROID_TX_LEGACY=1, so the
// old and new sound can be compared on the air.

#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace PiDroid {

class TxLeveler
{
public:
    struct Params
    {
        float sampleRate  = 8000.0f;
        float inputPad    = 0.25f;     // -12 dB, applied first
        bool  alc         = true;      // false: pad only (old "ALC off")
        float targetDbfs  = -20.0f;    // output RMS the ALC aims for
        float maxNetDb    = 18.0f;     // most net gain (raw -> out) it may add
        float gateDbfs    = -48.0f;    // raw RMS below which the gain holds
        bool  hpf         = true;      // high-pass before the ALC
        float hpfHz       = 100.0f;
        bool  limiter     = true;      // look-ahead limiter (false: hard clip)
        float ceilingDbfs = -2.0f;     // limiter ceiling
    };

    TxLeveler() { configure(Params()); }

    void configure(const Params& p)
    {
        p_ = p;
        const float fs = p_.sampleRate;

        targetRms_ = 32768.0f * std::pow(10.0f, p_.targetDbfs / 20.0f);
        maxGain_   = std::pow(10.0f, p_.maxNetDb / 20.0f) / p_.inputPad;
        gateRms_   = 32768.0f * std::pow(10.0f, p_.gateDbfs / 20.0f) * p_.inputPad;
        ceiling_   = std::min(32767.0f, 32768.0f * std::pow(10.0f, p_.ceilingDbfs / 20.0f));

        rmsCoef_     = coefFor(0.025f);    // 25 ms level detector
        attackCoef_  = coefFor(0.0125f);   // gain down: about 12 ms
        releaseCoef_ = coefFor(0.250f);    // gain up: about 250 ms
        limRelCoef_  = coefFor(0.060f);    // limiter recovery: about 60 ms

        // 2nd-order Butterworth high-pass.
        const double w0 = 2.0 * M_PI * p_.hpfHz / fs;
        const double al = std::sin(w0) / (2.0 * 0.70710678);
        const double c  = std::cos(w0);
        const double a0 = 1.0 + al;
        hb0_ = (1.0 + c) / 2.0 / a0;
        hb1_ = -(1.0 + c) / a0;
        hb2_ = hb0_;
        ha1_ = -2.0 * c / a0;
        ha2_ = (1.0 - al) / a0;

        n_ = std::max(1, int(std::lround(fs * 0.005f)));   // 5 ms look-ahead
        reset(false);
    }

    // Start of a transmission: clear the filter, limiter and statistics.
    // keepGain=true carries the ALC gain over from the last over, so the
    // first word of the next over is already at the right level instead of
    // starting at 0 dB and taking about a second to settle. The same mic and
    // the same voice need nearly the same gain; the fast attack and the
    // limiter cover a change.
    void reset(bool keepGain = false)
    {
        x1_ = x2_ = y1_ = y2_ = 0.0;
        rms2_  = 0.0f;
        if (keepGain)
            gain_ = std::max(kGainMin, std::min(maxGain_, gain_));
        else
            gain_ = 1.0f / p_.inputPad;  // net 0 dB until the ALC settles
        gainMin_ = 99.0f;
        gainMax_ = 0.0f;
        frames_  = 0;
        dly_.assign(n_, 0.0f);
        greq_.assign(n_, 1.0f);
        gmin_.assign(n_, 1.0f);
        gminSum_ = double(n_);
        pos_ = 0;
        limGain_ = 1.0f;
        rawPeak_ = prePeak_ = outPeak_ = 0.0f;
        limited_ = 0;
        samples_ = 0;
    }

    // One sample in (16-bit units), one sample out (16-bit units, never
    // beyond +/-32767). With the limiter on, the output is the input of
    // limiterDelay() samples ago.
    float process(float raw)
    {
        const float a0 = std::fabs(raw);
        if (a0 > rawPeak_) rawPeak_ = a0;
        ++samples_;

        float s = raw * p_.inputPad;

        if (!p_.alc)                     // old "ALC off": pad only
        {
            const float a = std::fabs(s);
            if (a > prePeak_) prePeak_ = a;
            if (a > outPeak_) outPeak_ = a;
            return s;
        }

        if (p_.hpf)
        {
            const double x = s;
            const double y = hb0_ * x + hb1_ * x1_ + hb2_ * x2_ - ha1_ * y1_ - ha2_ * y2_;
            x2_ = x1_; x1_ = x;
            y2_ = y1_; y1_ = y;
            s = float(y);
        }

        // ALC: same detector and timing as v3.0.2.
        rms2_ = (1.0f - rmsCoef_) * rms2_ + rmsCoef_ * s * s;
        const float rms = std::sqrt(rms2_ + 1.0f);
        float want = targetRms_ / rms;
        want = std::max(kGainMin, std::min(maxGain_, want));
        if (rms < gateRms_)
        {
            // idle noise only: hold, so pauses do not pump the gain up
        }
        else if (want < gain_) gain_ += (want - gain_) * attackCoef_;
        else                   gain_ += (want - gain_) * releaseCoef_;
        if (gain_ < gainMin_) gainMin_ = gain_;
        if (gain_ > gainMax_) gainMax_ = gain_;
        ++frames_;

        s *= gain_;
        const float a = std::fabs(s);
        if (a > prePeak_) prePeak_ = a;

        float out;
        if (!p_.limiter)
        {
            // v3.0.2: hard clip at -1 dBFS.
            if (a > kHardClip) ++limited_;
            out = std::max(-kHardClip, std::min(kHardClip, s));
        }
        else
        {
            // Look-ahead limiter. gReq is the gain this sample needs to stay
            // under the ceiling. The minimum over the last N samples, then
            // averaged over N, is never above the gain any sample in the
            // window needs, so the sample leaving the delay line is always
            // within the ceiling. A slow release keeps the gain from
            // fluttering at the voice pitch.
            const float req = (a > ceiling_) ? ceiling_ / a : 1.0f;
            greq_[pos_] = req;
            dly_[pos_]  = s;

            float mn = 1.0f;
            for (int i = 0; i < n_; ++i) mn = std::min(mn, greq_[i]);

            gminSum_ += double(mn) - double(gmin_[pos_]);
            gmin_[pos_] = mn;
            const float target = float(gminSum_ / n_);

            if (target < limGain_) limGain_ = target;
            else                   limGain_ += (target - limGain_) * limRelCoef_;

            pos_ = (pos_ + 1) % n_;
            out = dly_[pos_] * limGain_;     // oldest sample in the window
            if (limGain_ < 0.98f) ++limited_;
            out = std::max(-32767.0f, std::min(32767.0f, out));
        }

        const float ao = std::fabs(out);
        if (ao > outPeak_) outPeak_ = ao;
        return out;
    }

    // --- read-outs -------------------------------------------------------
    float gain()        const { return gain_; }        // ALC gain, applied after the pad
    float gainMin()     const { return gainMin_; }
    float gainMax()     const { return gainMax_; }
    long  frames()      const { return frames_; }
    float limiterGain() const { return limGain_; }
    int   limiterDelay() const { return p_.limiter && p_.alc ? n_ - 1 : 0; }
    float rawPeak()     const { return rawPeak_; }     // |raw| peak
    float prePeak()     const { return prePeak_; }     // peak after pad and ALC, before the limiter
    float outPeak()     const { return outPeak_; }     // peak actually sent
    unsigned long limited() const { return limited_; } // samples the limiter held back
    unsigned long samples() const { return samples_; }
    const Params& params() const { return p_; }

private:
    float coefFor(float seconds) const
    {
        return 1.0f - std::exp(-1.0f / (p_.sampleRate * seconds));
    }

    static constexpr float kGainMin  = 0.05f;
    static constexpr float kHardClip = 32440.0f;      // -1 dBFS, the v3.0.2 ceiling

    Params p_;
    float  targetRms_ = 0, maxGain_ = 0, gateRms_ = 0, ceiling_ = 0;
    float  rmsCoef_ = 0, attackCoef_ = 0, releaseCoef_ = 0, limRelCoef_ = 0;
    double hb0_ = 0, hb1_ = 0, hb2_ = 0, ha1_ = 0, ha2_ = 0;
    double x1_ = 0, x2_ = 0, y1_ = 0, y2_ = 0;

    float  rms2_ = 0, gain_ = 1, gainMin_ = 99, gainMax_ = 0;
    long   frames_ = 0;

    int    n_ = 40;
    int    pos_ = 0;
    std::vector<float> dly_, greq_, gmin_;
    double gminSum_ = 0;
    float  limGain_ = 1.0f;

    float  rawPeak_ = 0, prePeak_ = 0, outPeak_ = 0;
    unsigned long limited_ = 0, samples_ = 0;
};

} // namespace PiDroid
