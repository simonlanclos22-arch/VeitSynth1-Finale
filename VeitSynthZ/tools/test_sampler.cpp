// Offline check: loads each embedded wav, plays C3 & a few notes, reports peak + measured pitch, writes wavs.
#include "../Source/SamplerCore.h"
#include "../Source/SampleMap.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
using namespace veit;
int main(int, char** argv) {
    std::string dir = argv[1], out = argv[2];
    for (auto& info : kSamples) {
        std::string fn = info.resource; fn.replace(fn.rfind('_'), 1, ".");
        std::ifstream f(dir + "/" + fn, std::ios::binary); std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), {});
        Sample s; if (!loadWav16(b.data(), b.size(), s)) { printf("%s: load failed\n", info.name); return 1; }
        normalize(s); analyse(s); printf("%s analyse: root %.3f loop %d-%d (stored %.3f)\n", info.name, s.root, s.loopStart, s.loopEnd, info.root); s.root = info.root; s.loopStart = info.loopStart; s.loopEnd = info.loopEnd;
        for (int note : {48, 60, 36}) {
            auto sp = std::make_shared<Sample>(s); Voice v; v.prepare(44100); Params p; v.noteOn(sp, note, 1.f, p);
            std::vector<float> o; int N = 44100 * 4; double peak = 0;
            for (int i = 0; i < N; ++i) { if (i == 44100 * 3) v.noteOff(); float l, r; v.process(l, r); o.push_back(l); peak = std::max(peak, (double)std::fabs(l)); }
            // autocorrelation pitch of the sustained part (2.0-2.19 s)
            double want = 440 * std::pow(2.0, (note - 69) / 12.0); int a0 = 88200, W = 8192; double best = 0; int bk = 0;
            for (int k = (int)(44100 / 1500.0); k < (int)(44100 / 40.0); ++k) { double c = 0; for (int i = 0; i < W; ++i) c += o[a0+i] * o[a0+i+k]; if (c > best) { best = c; bk = k; } }
            double hz = 44100.0 / bk;
            printf("%-7s note %d peak %.3f  measured f0 %.1f Hz (expected %.1f)  tail-off %s\n", info.name, note, peak, hz, want, std::fabs(o.back()) < 1e-4 ? "ok" : "NOT silent");
        }
    }
}
