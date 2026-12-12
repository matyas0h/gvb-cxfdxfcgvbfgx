#include "../Source/AutoTuneCore.h"
#include <cstdio>
#include <random>
using namespace pitchcraft;
static const double FS = 48000.0;

static float measureHz(const std::vector<float>& x, size_t start, size_t len) {
    YinDetector y; y.prepare(FS, 60.f, 1200.f);
    std::vector<float> seg(x.begin() + start, x.begin() + start + len);
    float c; // average several frames
    double acc = 0; int cnt = 0;
    for (size_t s = 0; s + y.frameSize() <= len; s += 1024) { float f = y.detect(seg.data() + s, c); if (f > 0) { acc += f; ++cnt; } }
    return cnt ? (float) (acc / cnt) : 0.f;
}
static std::vector<float> run(std::vector<float> in, const Params& p) {
    AutoTuneCore core; core.prepare(FS, 1);
    float* ch[1];
    for (size_t i = 0; i < in.size(); i += 512) {
        size_t n = std::min<size_t>(512, in.size() - i);
        ch[0] = in.data() + i; core.process(ch, 1, (int) n, p);
    }
    return in;
}
static float rms(const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return (float) std::sqrt(s / (b - a)); }
static std::vector<float> sine(float hz, int n, float amp = 0.5f) { std::vector<float> v(n); for (int i = 0; i < n; ++i) v[i] = amp * std::sin(2 * kPi * hz * i / FS); return v; }
static std::vector<float> saw(float hz, int n) { std::vector<float> v(n); double ph = 0; for (int i = 0; i < n; ++i) { v[i] = 0.3f * (float) (2 * ph - 1); ph += hz / FS; ph -= std::floor(ph); } return v; }
static int fails = 0;
static void check(const char* name, bool ok, float val, const char* exp) { std::printf("%-46s %s  (got %.3f, expected %s)\n", name, ok ? "PASS" : "FAIL", val, exp); if (!ok) ++fails; }

int main() {
    const int N = (int) FS * 2; Params p; p.retuneMs = 0;
    { // 30 cents sharp A4 -> 440
        auto in = sine(440.f * std::pow(2.f, 30.f / 1200.f), N); auto out = run(in, p);
        float f = measureHz(out, N - 24000, 24000); check("A4 +30c, chromatic, instant", std::fabs(f - 440.f) < 1.0f, f, "440 +-1");
        check("  level preserved", std::fabs(rms(out, N-24000, N) / rms(in, N-24000, N) - 1.f) < 0.1f, rms(out, N-24000, N) / rms(in, N-24000, N), "1.0 +-0.1");
    }
    { // 40 cents flat A4
        auto out = run(sine(440.f * std::pow(2.f, -40.f / 1200.f), N), p);
        float f = measureHz(out, N - 24000, 24000); check("A4 -40c", std::fabs(f - 440.f) < 1.0f, f, "440 +-1");
    }
    { // in tune: untouched & no comb
        auto in = sine(440.f, N); auto out = run(in, p);
        float f = measureHz(out, N - 24000, 24000);
        check("A4 in tune stays 440", std::fabs(f - 440.f) < 0.5f, f, "440 +-0.5");
        check("  in-tune level (no comb)", std::fabs(rms(out, N-24000, N) / rms(in, N-24000, N) - 1.f) < 0.03f, rms(out, N-24000, N) / rms(in, N-24000, N), "1.0 +-0.03");
    }
    { // sawtooth ~ G#3 area, chromatic
        float src = 200.f * std::pow(2.f, 40.f / 1200.f); auto out = run(saw(src, N), p);
        float exp = 440.f * std::pow(2.f, (56 - 69) / 12.f); float f = measureHz(out, N - 24000, 24000);
        check("saw 200Hz+40c chromatic -> G#3", std::fabs(f - exp) < 1.5f, f, "207.65 +-1.5");
    }
    { // C major: A# input should snap to A or B, not stay
        Params q = p; q.scale = 1; q.key = 0;
        float src = 440.f * std::pow(2.f, 0.9f / 12.f); auto out = run(sine(src, N), q);
        float f = measureHz(out, N - 24000, 24000);
        check("C major: A#4(+90c from A) -> B4 or A4", std::fabs(f - 493.88f) < 1.5f || std::fabs(f - 440.f) < 1.5f, f, "440 or 493.88");
    }
    { // flex tolerance 50c leaves 30c error alone
        Params q = p; q.flexCents = 50.f; auto in = sine(440.f * std::pow(2.f, 30.f / 1200.f), N); auto out = run(in, q);
        float f = measureHz(out, N - 24000, 24000); check("flex 50c leaves +30c alone", std::fabs(f - 447.8f) < 1.0f, f, "447.8 +-1");
    }
    { // slow retune: partway at 100ms, converged at 2s
        Params q = p; q.retuneMs = 300.f; auto in = sine(440.f * std::pow(2.f, 35.f / 1200.f), N); auto out = run(in, q);
        float fe = measureHz(out, N - 12000, 12000); check("retune 300ms converges after 2s", std::fabs(fe - 440.f) < 1.5f, fe, "440 +-1.5");
    }
    { // note step 440 -> 494 (B4) with retune 0 in C major: must stay finite, end on B4
        std::vector<float> v(N); double ph=0; for(int i=0;i<N;++i){ float f=(i<N/2)?440.f*1.01f:493.88f*0.985f; ph+=f/FS; v[i]=0.5f*(float)std::sin(2*kPi*ph);} Params q=p; q.scale=1;
        auto out=run(v,q); bool fin=true; for(float x:out) if(!std::isfinite(x)||std::fabs(x)>1.5f) fin=false; float f=measureHz(out,N-24000,24000);
        check("note step stays bounded", fin, rms(out,0,N), "finite, |x|<1.5"); check("  ends on B4", std::fabs(f-493.88f)<1.5f, f, "493.88 +-1.5");
    }
    { // MIDI mode: held D (pc 2) -> A4 +10c snaps to D
        Params q = p; q.useMidi = true; q.midiMask = 1u << 2;
        auto out = run(sine(440.f * std::pow(2.f, 0.1f / 12.f), N), q);
        float f = measureHz(out, N - 24000, 24000);
        float cand[3] = {293.66f, 587.33f, 440.f}; (void) cand;
        check("MIDI mode held D -> nearest D (D5 587.33)", std::fabs(f - 587.33f) < 2.f, f, "587.33 +-2");
    }
    { // silence & noise safe
        std::vector<float> z(N, 0.f); auto out = run(z, p); check("silence -> silence", rms(out, 0, N) == 0.f, rms(out, 0, N), "0");
        std::mt19937 g(1); std::normal_distribution<float> d(0.f, 0.1f); std::vector<float> nz(N); for (auto& v : nz) v = d(g);
        auto o = run(nz, p); bool fin = true; for (float v : o) if (!std::isfinite(v)) fin = false;
        check("noise stays finite", fin, rms(o, 0, N), "finite");
    }
    { // vibrato singer: 440Hz +-40c @5.5Hz sine; retune 0 should flatten vibrato
        std::vector<float> v(N); double ph = 0; for (int i = 0; i < N; ++i) { float cents = 40.f * std::sin(2 * kPi * 5.5f * i / FS); ph += 440.0 * std::pow(2.0, cents / 1200.0) / FS; v[i] = 0.5f * (float) std::sin(2 * kPi * ph); }
        auto out = run(v, p); float f = measureHz(out, N - 24000, 24000);
        check("vibrato flattened to ~440", std::fabs(f - 440.f) < 3.f, f, "440 +-3");
    }
    std::printf("\n%d failure(s)\n", fails); return fails;
}
