// Veit SynthZ sampler core (no JUCE dependency). Plays tones unaltered, repitched by keyboard note.
#pragma once
#include <vector>
#include <memory>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace veit {

struct Sample {
    std::vector<float> L, R;
    double sampleRate = 44100, root = 60; // root = MIDI note (fractional) of the recorded tone
    int loopStart = 0, loopEnd = 0;       // loopEnd <= loopStart means "no loop"
    int frames() const { return (int)L.size(); }
};

// Parses a 16-bit PCM WAV (mono or stereo) from memory.
inline bool loadWav16(const unsigned char* d, size_t n, Sample& s) {
    if (n < 44 || std::memcmp(d, "RIFF", 4) || std::memcmp(d + 8, "WAVE", 4)) return false;
    size_t p = 12; int ch = 2, bits = 16; uint32_t sr = 44100;
    while (p + 8 <= n) {
        uint32_t sz; std::memcpy(&sz, d + p + 4, 4);
        if (!std::memcmp(d + p, "fmt ", 4)) {
            uint16_t c, b; std::memcpy(&c, d + p + 10, 2); std::memcpy(&sr, d + p + 12, 4); std::memcpy(&b, d + p + 22, 2); ch = c; bits = b;
        } else if (!std::memcmp(d + p, "data", 4)) {
            if (bits != 16 || ch < 1 || ch > 2) return false;
            size_t frames = std::min<size_t>(sz, n - p - 8) / (2 * ch);
            s.L.resize(frames); s.R.resize(frames); s.sampleRate = sr;
            const int16_t* q = (const int16_t*)(d + p + 8);
            for (size_t i = 0; i < frames; ++i) { s.L[i] = q[i*ch] / 32768.f; s.R[i] = q[i*ch + (ch - 1)] / 32768.f; }
            return true;
        }
        p += 8 + sz + (sz & 1);
    }
    return false;
}

// Scales a sample so its loudest point sits at targetPeak (level only; tone is untouched).
inline void normalize(Sample& s, float targetPeak = 0.7f) {
    float pk = 1e-9f; for (size_t i = 0; i < s.L.size(); ++i) pk = std::max({pk, std::fabs(s.L[i]), std::fabs(s.R[i])});
    float g = targetPeak / pk; for (auto& v : s.L) v *= g; for (auto& v : s.R) v *= g;
}

// Finds the pitch (MIDI note, fractional) of a loaded sound and a period-aligned loop region.
// Returns true when the sound is clearly pitched. If not, root=60 and no loop is set.
inline bool analyse(Sample& s) {
    const int N = s.frames(); const double sr = s.sampleRate; s.loopStart = s.loopEnd = 0; s.root = 60;
    if (N < 8192 * 2) return false;
    const int W = 4096, lo = std::max(8, (int)(sr / 1500)), hi = std::min(W / 2, (int)(sr / 50));
    std::vector<double> f0s, confs; std::vector<float> m(W);
    for (int st = (int)(N * 0.15); st + W + hi < N && st < (int)(N * 0.85); st += W) {
        double e0 = 0; for (int i = 0; i < W; ++i) { m[i] = 0.5f * (s.L[st + i] + s.R[st + i]); e0 += m[i] * m[i]; }
        if (e0 < 1e-6) continue;
        std::vector<double> ac(hi + 1, 0.0); double best = -1;
        for (int k = lo; k < hi; ++k) { double c = 0; for (int i = 0; i < W; ++i) c += m[i] * 0.5f * (s.L[st + i + k] + s.R[st + i + k]); ac[k] = c; best = std::max(best, c); }
        int bk = 0; // shortest lag that is a local peak within 90% of the best -> avoids octave-down errors
        for (int k = lo + 1; k < hi - 1; ++k) if (ac[k] >= 0.9 * best && ac[k] >= ac[k-1] && ac[k] >= ac[k+1]) { bk = k; break; }
        if (!bk) continue;
        { double y0 = ac[bk-1], y1 = ac[bk], y2 = ac[bk+1], dn = y0 - 2*y1 + y2; double d = dn != 0 ? 0.5 * (y0 - y2) / dn : 0; f0s.push_back(sr / (bk + d)); confs.push_back(y1 / e0); }
        continue;
        f0s.push_back(sr / bk); confs.push_back(best / e0);
    }
    if (f0s.empty()) return false;
    auto med = [](std::vector<double> v) { std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
    double f0 = med(f0s), conf = med(confs);
    if (conf < 0.6) return false;
    s.root = 69 + 12 * std::log2(f0 / 440.0);
    double per = sr / f0; int s0 = (int)(N * 0.35), ls = s0;
    for (int i = s0; i < s0 + 4000 && i + 1 < N; ++i) if (s.L[i] <= 0 && s.L[i + 1] > 0) { ls = i; break; }
    int nper = std::max(1, (int)std::lround((N * 0.85 - ls) / per));
    s.loopStart = ls; s.loopEnd = (int)std::lround(ls + nper * per);
    if (s.loopEnd >= N - 2 || s.loopStart < 960) s.loopStart = s.loopEnd = 0;
    return true;
}

struct Params { float tuneCents = 0, attackMs = 4, decayMs = 200, sustain = 1, releaseMs = 150; bool loop = true; };

class Voice {
public:
    void prepare(double hostRate) { host = hostRate; }
    bool active() const { return stage != Idle; }
    bool held() const { return stage == Attack || stage == Decay || stage == Sustain; }
    int note() const { return midi; }
    void noteOn(std::shared_ptr<const Sample> smp, int midiNote, float velocity, const Params& p) {
        keep = std::move(smp); s = keep.get(); midi = midiNote; vel = velocity; pos = 0; env = 0; stage = Attack;
        rate = (s->sampleRate / host) * std::pow(2.0, (midiNote - s->root + p.tuneCents / 100.0) / 12.0);
        attInc = 1.f / std::max(1.f, (float)(p.attackMs * 0.001 * host));
        decCoef = std::exp(-4.f / std::max(1.f, (float)(p.decayMs * 0.001 * host)));
        relCoef = std::exp(-5.f / std::max(1.f, (float)(p.releaseMs * 0.001 * host)));
        sus = std::clamp(p.sustain, 0.f, 1.f);
        looping = p.loop && s->loopEnd > s->loopStart + 64;
    }
    void noteOff() { if (held()) stage = Release; }
    void process(float& outL, float& outR) {
        outL = outR = 0; if (!s || stage == Idle) return;
        const int N = s->frames(); const int xf = std::min(960, s->loopStart);
        float l, r; fetch(pos, l, r);
        if (looping && xf > 0 && pos >= s->loopEnd - xf) {
            float t = (float)((pos - (s->loopEnd - xf)) / xf), l2, r2;
            fetch(pos - (s->loopEnd - s->loopStart), l2, r2);
            float a = std::cos(0.5f * 3.14159265f * t), b = std::sin(0.5f * 3.14159265f * t);
            l = l * a + l2 * b; r = r * a + r2 * b;
        }
        pos += rate;
        if (looping && pos >= s->loopEnd) pos -= (s->loopEnd - s->loopStart);
        if (pos >= N - 2) { stage = Idle; env = 0; return; }
        switch (stage) {
            case Attack:  env += attInc; if (env >= 1.f) { env = 1.f; stage = Decay; } break;
            case Decay:   env = sus + (env - sus) * decCoef; if (env - sus < 0.0005f) { env = sus; stage = Sustain; } break;
            case Sustain: env = sus; break;
            case Release: env *= relCoef; if (env < 0.0005f) { env = 0; stage = Idle; } break;
            default: break;
        }
        float g = vel * env; outL = l * g; outR = r * g;
    }
private:
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    void fetch(double p, float& l, float& r) const { // 4-point Hermite
        int i = (int)p; float f = (float)(p - i); const int N = s->frames();
        auto at = [&](const std::vector<float>& v, int k) { return v[std::clamp(k, 0, N - 1)]; };
        auto h = [&](const std::vector<float>& v) {
            float y0 = at(v, i-1), y1 = at(v, i), y2 = at(v, i+1), y3 = at(v, i+2);
            float c0 = y1, c1 = .5f*(y2-y0), c2 = y0 - 2.5f*y1 + 2*y2 - .5f*y3, c3 = .5f*(y3-y0) + 1.5f*(y1-y2);
            return ((c3*f + c2)*f + c1)*f + c0; };
        l = h(s->L); r = h(s->R);
    }
    std::shared_ptr<const Sample> keep; const Sample* s = nullptr;
    double host = 44100, pos = 0, rate = 1; int midi = -1; Stage stage = Idle; bool looping = true;
    float vel = 1, env = 0, sus = 1, attInc = 1, decCoef = .99f, relCoef = .99f;
};
} // namespace veit
