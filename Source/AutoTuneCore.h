// Pitchcraft DSP core - original implementation, no JUCE dependency.
// YIN pitch detection -> scale/MIDI note quantiser -> retune smoothing -> time-domain pitch shifter.
#pragma once
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>

namespace pitchcraft {

constexpr float kPi = 3.14159265358979f;

// ---------------------------------------------------------------- YIN detector
class YinDetector {
public:
    void prepare(double sampleRate, float minHz = 70.f, float maxHz = 1000.f) {
        fs = sampleRate;
        tauMin = std::max(2, (int) std::floor(sampleRate / maxHz));
        tauMax = (int) std::ceil(sampleRate / minHz);
        diff.assign((size_t) tauMax + 2, 0.f);
        cmnd.assign((size_t) tauMax + 2, 1.f);
    }
    int frameSize() const { return 2 * tauMax; }

    // x holds frameSize() samples, oldest first. Returns f0 in Hz, or 0 if unvoiced.
    float detect(const float* x, float& confidence) {
        confidence = 0.f;
        const int W = tauMax;
        double e = 0.0;
        for (int i = 0; i < 2 * W; ++i) e += (double) x[i] * x[i];
        if (std::sqrt(e / (2.0 * W)) < 0.002) return 0.f;          // ~ -54 dBFS gate

        for (int tau = 1; tau <= tauMax; ++tau) {
            double s = 0.0;
            for (int j = 0; j < W; ++j) { const float d = x[j] - x[j + tau]; s += (double) d * d; }
            diff[(size_t) tau] = (float) s;
        }
        double run = 0.0;
        cmnd[0] = 1.f;
        for (int tau = 1; tau <= tauMax; ++tau) {
            run += diff[(size_t) tau];
            cmnd[(size_t) tau] = run > 0.0 ? (float) (diff[(size_t) tau] * tau / run) : 1.f;
        }

        const float threshold = 0.15f;
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau) {
            if (cmnd[(size_t) tau] < threshold) {
                while (tau + 1 < tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0) {
            float m = 1e9f; int arg = -1;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (cmnd[(size_t) tau] < m) { m = cmnd[(size_t) tau]; arg = tau; }
            if (arg < 0 || m > 0.35f) return 0.f;
            best = arg;
        }
        float t = (float) best;
        if (best > 1 && best < tauMax) {
            const float a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
            const float den = a - 2.f * b + c;
            if (std::fabs(den) > 1e-9f) t += 0.5f * (a - c) / den;
        }
        confidence = 1.f - cmnd[(size_t) best];
        return (float) (fs / t);
    }
private:
    double fs = 48000.0;
    int tauMin = 48, tauMax = 686;
    std::vector<float> diff, cmnd;
};

// ---------------------------------------------------------------- pitch shifter
// Two delay-line taps, Hann cross-faded (window sum == 1). The delay sweeps at (1 - ratio) samples/sample.
// The grain length is an EVEN multiple of the detected pitch period, so both the tap spacing (L/2) and the
// wrap jump (L) are whole periods: the two taps stay phase-coherent and the shifted pitch stays exact.
class PitchShifter {
public:
    static constexpr float kMinDelay = 2.f;
    void prepare(double sampleRate) {
        fs = (float) sampleRate;
        int n = 1;
        while (n < (int) (sampleRate * 0.25)) n <<= 1;
        buf.assign((size_t) n, 0.f);
        mask = n - 1; w = 0; phase = 0.5f;
        dryDelay = 0.015f * fs + kMinDelay;
        setPeriod(100.f);
        grain = grainTarget;
    }
    int latencySamples() const { return (int) std::lround(dryDelay); }
    void setPeriod(float periodSamples) {
        const float T = std::clamp(periodSamples, 16.f, 2000.f);
        const int K = 2 * std::max(1, (int) std::lround(0.03f * fs / (2.f * T)));
        grainTarget = (float) K * T;
    }
    float process(float in, float ratio, float wet) {
        buf[(size_t) w] = in;
        grain += std::clamp(grainTarget - grain, -0.02f, 0.02f);   // slew: keeps pitch error < 2% while L changes
        phase -= (ratio - 1.f) / grain;
        phase -= std::floor(phase);
        float p2 = phase + 0.5f; p2 -= std::floor(p2);
        const float w1 = 0.5f - 0.5f * std::cos(2.f * kPi * phase);
        const float w2 = 0.5f - 0.5f * std::cos(2.f * kPi * p2);
        const float shifted = w1 * read(phase * grain + kMinDelay) + w2 * read(p2 * grain + kMinDelay);
        const float dry = read(dryDelay);
        w = (w + 1) & mask;
        return dry + wet * (shifted - dry);
    }
private:
    float read(float delay) const {
        const float pos = (float) w - delay;
        const int i0 = (int) std::floor(pos);
        const float fr = pos - (float) i0;
        const float a = buf[(size_t) (i0 & mask)], b = buf[(size_t) ((i0 + 1) & mask)];
        return a + fr * (b - a);
    }
    std::vector<float> buf;
    int mask = 0, w = 0;
    float fs = 48000.f, phase = 0.5f, grain = 1440.f, grainTarget = 1440.f, dryDelay = 722.f;
};

// ---------------------------------------------------------------- core
struct Params {
    int   key = 0;               // 0 = C ... 11 = B
    int   scale = 0;             // 0 chromatic,1 major,2 minor,3 harm.minor,4 maj pent,5 min pent,6 custom
    float retuneMs = 20.f;       // 0 = instant (hard-tune effect)
    float flexCents = 0.f;       // tolerance: pitch inside this window is left alone
    float amount = 1.f;          // 0..1 correction depth
    float mix = 1.f;             // 0..1 dry/wet
    float refA = 440.f;          // tuning reference
    bool  useMidi = false;       // target pitch classes come from held MIDI notes
    unsigned customMask = 0xFFF; // bit i = pitch class i (absolute, C = 0)
    unsigned midiMask = 0;       // bit i = pitch class currently held
};

class AutoTuneCore {
public:
    void prepare(double sampleRate, int numChannels) {
        fs = sampleRate;
        nCh = std::max(1, numChannels);
        yin.prepare(sampleRate);
        const int F = yin.frameSize();
        int n = 1; while (n < F * 2) n <<= 1;
        hist.assign((size_t) n, 0.f); hmask = n - 1; hw = 0;
        frame.assign((size_t) F, 0.f);
        hop = std::max(64, (int) (0.008 * sampleRate));
        sinceHop = 0;
        shifters.assign((size_t) nCh, PitchShifter());
        for (auto& s : shifters) s.prepare(sampleRate);
        corr = 0.f; ratioT = ratioS = 1.f; gT = gS = 0.f; lastDesired = 0.f; unvoiced = 99;
        lastF0 = 0.f; lastTargetMidi = 0.f;
    }
    int latencySamples() const { return shifters.empty() ? 0 : (int) std::lround(shifters[0].latencySamples()); }
    float detectedHz() const { return lastF0; }
    float targetMidi() const { return lastTargetMidi; }
    float correctionSemitones() const { return corr; }

    void process(float* const* ch, int channels, int n, const Params& p) {
        const int nc = std::min(channels, nCh);
        for (int i = 0; i < n; ++i) {
            float mono = 0.f;
            for (int c = 0; c < nc; ++c) mono += ch[c][i];
            hist[(size_t) hw] = mono / (float) nc;
            hw = (hw + 1) & hmask;
            if (++sinceHop >= hop) { sinceHop = 0; analyse(p); }
            ratioS += 0.01f * (ratioT - ratioS);
            gS     += 0.005f * (gT - gS);
            const float wet = gS * std::clamp(p.mix, 0.f, 1.f);
            for (int c = 0; c < nc; ++c) ch[c][i] = shifters[(size_t) c].process(ch[c][i], ratioS, wet);
        }
    }

    static unsigned buildMask(const Params& p) {
        if (p.useMidi) return p.midiMask & 0xFFFu;
        if (p.scale == 6) return p.customMask & 0xFFFu;
        static const int iv[6][8] = {
            {0,1,2,3,4,5,6,7}, {0,2,4,5,7,9,11,-1}, {0,2,3,5,7,8,10,-1},
            {0,2,3,5,7,8,11,-1}, {0,2,4,7,9,-1,-1,-1}, {0,3,5,7,10,-1,-1,-1} };
        unsigned m = 0;
        if (p.scale <= 0) return 0xFFFu;
        const int s = std::min(p.scale, 5);
        for (int k = 0; k < 8; ++k) if (iv[s][k] >= 0) m |= 1u << ((p.key + iv[s][k]) % 12);
        return m;
    }
    static float nearestAllowed(float m, unsigned mask) {
        const int base = (int) std::floor(m);
        float best = m, bd = 1e9f;
        for (int n = base - 7; n <= base + 8; ++n) {
            const int pc = ((n % 12) + 12) % 12;
            if (!((mask >> pc) & 1u)) continue;
            const float d = std::fabs(m - (float) n);
            if (d < bd) { bd = d; best = (float) n; }
        }
        return best;
    }
private:
    void analyse(const Params& p) {
        const int F = (int) frame.size();
        for (int k = 0; k < F; ++k) frame[(size_t) k] = hist[(size_t) ((hw - F + k) & hmask)];
        float conf = 0.f;
        const float f0 = yin.detect(frame.data(), conf);
        const unsigned mask = buildMask(p);
        float desired = 0.f;
        lastF0 = f0;
        if (f0 > 0.f && mask != 0) {
            for (auto& s : shifters) s.setPeriod((float) fs / f0);
            const float m = 69.f + 12.f * std::log2(f0 / p.refA);
            const float target = nearestAllowed(m, mask);
            const float err = target - m;
            const float mag = std::max(0.f, std::fabs(err) - p.flexCents / 100.f);
            desired = std::copysign(mag, err) * std::clamp(p.amount, 0.f, 1.f);
            lastDesired = desired; unvoiced = 0; lastTargetMidi = target;
        } else {
            desired = (++unvoiced <= 3) ? lastDesired : 0.f;      // brief hold through detection dropouts
            if (unvoiced > 3) lastTargetMidi = 0.f;
        }
        const float hopMs = 1000.f * (float) hop / (float) fs;
        const float a = p.retuneMs < 1.f ? 1.f : 1.f - std::exp(-hopMs / p.retuneMs);
        corr += a * (desired - corr);
        corr = std::clamp(corr, -12.f, 12.f);
        ratioT = std::exp2(corr / 12.f);
        // below ~2 cents the dry tap is used, so in-tune notes don't get comb-filtered by the crossfade
        const float x = std::clamp((std::fabs(corr) - 0.02f) / 0.13f, 0.f, 1.f);
        gT = x * x * (3.f - 2.f * x);
    }
    double fs = 48000.0;
    int nCh = 2, hop = 384, sinceHop = 0, hw = 0, hmask = 0, unvoiced = 99;
    YinDetector yin;
    std::vector<float> hist, frame;
    std::vector<PitchShifter> shifters;
    float corr = 0.f, ratioT = 1.f, ratioS = 1.f, gT = 0.f, gS = 0.f, lastDesired = 0.f, lastF0 = 0.f, lastTargetMidi = 0.f;
};

} // namespace pitchcraft
