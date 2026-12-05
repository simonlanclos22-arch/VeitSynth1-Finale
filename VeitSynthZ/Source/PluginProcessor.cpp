// Veit SynthZ - sampler synth: your tones (unaltered) + your own FLAC/MP3 sounds, ADSR, filter, delay, reverb, presets.
#include "PluginProcessor.h"
#include "Editor.h"
#include <BinaryData.h>

using namespace juce;

SynthZProcessor::SynthZProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", layout()) {
    formats.registerBasicFormats();
    for (int i = 0; i < kNumSamples; ++i) {
        int size = 0; const char* data = BinaryData::getNamedResource(kSamples[i].resource, size);
        auto s = std::make_shared<veit::Sample>();
        if (data && veit::loadWav16((const unsigned char*)data, (size_t)size, *s)) {
            veit::normalize(*s);
            s->root = kSamples[i].root; s->loopStart = kSamples[i].loopStart; s->loopEnd = kSamples[i].loopEnd;
            slots.push_back({ kSamples[i].name, s, false, {} });
        }
    }
    currentPresetName = "Init";
}

AudioProcessorValueTreeState::ParameterLayout SynthZProcessor::layout() {
    AudioProcessorValueTreeState::ParameterLayout l;
    auto F = [&](const char* id, const char* nm, NormalisableRange<float> r, float def) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{ id, 1 }, nm, r, def)); };
    l.add(std::make_unique<AudioParameterInt>(ParameterID{ "instrument", 1 }, "Sound", 0, kMaxSlots - 1, 0));
    F("gain", "Gain (dB)", { -24.f, 12.f }, 0.f);
    F("tune", "Tune (cents)", { -100.f, 100.f }, 0.f);
    F("attack", "Attack (ms)", { 1.f, 5000.f, 0.f, 0.35f }, 4.f);
    F("decay", "Decay (ms)", { 5.f, 5000.f, 0.f, 0.35f }, 200.f);
    F("sustain", "Sustain", { 0.f, 1.f }, 1.f);
    F("release", "Release (ms)", { 5.f, 8000.f, 0.f, 0.35f }, 150.f);
    l.add(std::make_unique<AudioParameterBool>(ParameterID{ "loop", 1 }, "Loop long notes", true));
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{ "ftype", 1 }, "Filter type", StringArray{ "Low Pass", "High Pass", "Band Pass" }, 0));
    F("cutoff", "Cutoff (Hz)", { 20.f, 20000.f, 0.f, 0.3f }, 20000.f);
    F("reso", "Resonance", { 0.f, 1.f }, 0.15f);
    F("dtime", "Delay time (ms)", { 10.f, 2000.f, 0.f, 0.5f }, 350.f);
    F("dfb", "Delay feedback", { 0.f, 0.95f }, 0.35f);
    F("dmix", "Delay mix", { 0.f, 1.f }, 0.f);
    F("rsize", "Reverb size", { 0.f, 1.f }, 0.6f);
    F("rdamp", "Reverb damping", { 0.f, 1.f }, 0.5f);
    F("rmix", "Reverb mix", { 0.f, 1.f }, 0.f);
    return l;
}

void SynthZProcessor::prepareToPlay(double rate, int) {
    sr = rate; for (auto& v : voices) v.prepare(rate);
    for (auto& d : dBuf) d.assign((size_t)(rate * 2.2), 0.f);
    dPos = 0; dSmooth = 0; svf[0] = svf[1] = {}; dLp[0] = dLp[1] = 0;
    reverb.setSampleRate(rate); reverb.reset();
}

void SynthZProcessor::processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) {
    ScopedNoDenormals nd; buf.clear();
    const int n = buf.getNumSamples();
    keyboardState.processNextMidiBuffer(midi, 0, n, true);   // on-screen keys in, incoming notes shown on the keyboard
    auto P = [&](const char* id) { return (float)*apvts.getRawParameterValue(id); };
    veit::Params p; p.tuneCents = P("tune"); p.attackMs = P("attack"); p.decayMs = P("decay"); p.sustain = P("sustain");
    p.releaseMs = P("release"); p.loop = P("loop") > 0.5f;
    const int instr = (int)P("instrument");
    float* L = buf.getWritePointer(0); float* R = buf.getWritePointer(1);

    int pos = 0;
    auto render = [&](int end) {
        for (; pos < end; ++pos) { float l = 0, r = 0;
            for (auto& v : voices) if (v.active()) { float a, b; v.process(a, b); l += a; r += b; }
            L[pos] = l; R[pos] = r; } };
    for (auto meta : midi) {
        render(meta.samplePosition);
        auto m = meta.getMessage();
        if (m.isNoteOn()) {
            std::shared_ptr<veit::Sample> s;
            { SpinLock::ScopedTryLockType lk(slotLock); if (lk.isLocked() && instr < (int)slots.size()) s = slots[(size_t)instr].smp; }
            if (s) {
                veit::Voice* pick = nullptr; for (auto& v : voices) if (!v.active()) { pick = &v; break; }
                if (!pick) pick = &voices[nextSteal++ % voices.size()];
                pick->noteOn(s, m.getNoteNumber(), m.getFloatVelocity(), p);
            }
        } else if (m.isNoteOff()) { for (auto& v : voices) if (v.held() && v.note() == m.getNoteNumber()) { v.noteOff(); break; } }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v.noteOff();
    }
    render(n);

    // ---- filter (bypassed when fully open so the original tone is untouched)
    const int ft = (int)P("ftype"); const float cut = P("cutoff");
    if (!(ft == 0 && cut >= 19500.f)) {
        const float Q = 0.6f + P("reso") * 11.f, Rr = 1.f / (2.f * Q);
        const float g = std::tan(MathConstants<float>::pi * jmin(cut, (float)sr * 0.45f) / (float)sr), h = 1.f / (1.f + 2.f * Rr * g + g * g);
        for (int c = 0; c < 2; ++c) { float* d = c ? R : L; auto& f = svf[c];
            for (int i = 0; i < n; ++i) {
                float hp = (d[i] - (2.f * Rr + g) * f.s1 - f.s2) * h, bp = g * hp + f.s1; f.s1 = g * hp + bp;
                float lp = g * bp + f.s2; f.s2 = g * bp + lp;
                d[i] = ft == 0 ? lp : (ft == 1 ? hp : bp * 2.f * Rr); } }
    }
    // ---- delay
    const float dmix = P("dmix");
    if (dmix > 0.001f && !dBuf[0].empty()) {
        const float fb = P("dfb"), target = jmin(P("dtime") * 0.001f * (float)sr, (float)dBuf[0].size() - 4.f); const int sz = (int)dBuf[0].size();
        for (int i = 0; i < n; ++i) {
            dSmooth += (target - dSmooth) * 0.002f;
            float rp = (float)dPos - dSmooth; if (rp < 0) rp += (float)sz;
            int i0 = (int)rp, i1 = (i0 + 1) % sz; float fr = rp - (float)i0;
            for (int c = 0; c < 2; ++c) { float* d = c ? R : L;
                float del = dBuf[c][(size_t)i0] * (1.f - fr) + dBuf[c][(size_t)i1] * fr;
                dLp[c] += 0.45f * (del - dLp[c]);                      // darkens each repeat a little
                dBuf[c][(size_t)dPos] = d[i] + dLp[c] * fb;
                d[i] += del * dmix; }
            dPos = (dPos + 1) % sz; }
    }
    // ---- reverb
    const float rmix = P("rmix");
    if (rmix > 0.001f) {
        Reverb::Parameters rp; rp.roomSize = P("rsize"); rp.damping = P("rdamp"); rp.wetLevel = rmix * 0.6f;
        rp.dryLevel = 1.f - rmix * 0.4f; rp.width = 1.f; rp.freezeMode = 0.f; reverb.setParameters(rp);
        reverb.processStereo(L, R, n);
    }
    buf.applyGain(Decibels::decibelsToGain(P("gain")));
    // soft safety limiter: untouched below 0.9, smoothly rounds peaks above it so resonance/delay/reverb can't clip the output
    for (int c = 0; c < 2; ++c) { float* d = buf.getWritePointer(c);
        for (int i = 0; i < n; ++i) { float a = std::fabs(d[i]); if (a > 0.9f) d[i] = std::copysign(0.9f + 0.1f * std::tanh((a - 0.9f) / 0.1f), d[i]); } }
}

// ---------------- sounds
int SynthZProcessor::numSounds() const { SpinLock::ScopedLockType l(slotLock); return (int)slots.size(); }
String SynthZProcessor::soundName(int i) const { SpinLock::ScopedLockType l(slotLock); return i >= 0 && i < (int)slots.size() ? slots[(size_t)i].name : String(); }
std::shared_ptr<veit::Sample> SynthZProcessor::soundAt(int i) const { SpinLock::ScopedLockType l(slotLock); return i >= 0 && i < (int)slots.size() ? slots[(size_t)i].smp : nullptr; }
bool SynthZProcessor::isUserSound(int i) const { SpinLock::ScopedLockType l(slotLock); return i >= 0 && i < (int)slots.size() && slots[(size_t)i].user; }
int SynthZProcessor::selectedSound() const { return jlimit(0, jmax(0, numSounds() - 1), (int)*apvts.getRawParameterValue("instrument")); }
void SynthZProcessor::selectSound(int slot) { setParam("instrument", (float)jlimit(0, jmax(0, numSounds() - 1), slot)); }
void SynthZProcessor::selectSoundByName(const String& name) { for (int i = 0; i < numSounds(); ++i) if (soundName(i) == name) { selectSound(i); return; } }
void SynthZProcessor::setSoundRoot(int slot, double midi) { if (auto s = soundAt(slot)) s->root = midi; }
void SynthZProcessor::setParam(const String& id, float v) { if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost(p->convertTo0to1(v)); }

int SynthZProcessor::addUserSound(const File& f, double rootOverride) {
    { SpinLock::ScopedLockType l(slotLock);
      for (size_t i = 0; i < slots.size(); ++i) if (slots[i].user && slots[i].path == f.getFullPathName()) return (int)i;
      if ((int)slots.size() >= kMaxSlots) return -1; }
    std::unique_ptr<AudioFormatReader> rd(formats.createReaderFor(f));
    if (!rd || rd->lengthInSamples < 256) return -1;
    const int n = (int)jmin<int64>(rd->lengthInSamples, (int64)(rd->sampleRate * 60));
    AudioBuffer<float> b(2, n);
    if (!rd->read(&b, 0, n, 0, true, true)) return -1;
    if (rd->numChannels < 2) b.copyFrom(1, 0, b, 0, 0, n);
    auto s = std::make_shared<veit::Sample>(); s->sampleRate = rd->sampleRate;
    s->L.assign(b.getReadPointer(0), b.getReadPointer(0) + n); s->R.assign(b.getReadPointer(1), b.getReadPointer(1) + n);
    veit::normalize(*s); veit::analyse(*s);
    if (rootOverride >= 0) s->root = rootOverride;
    SpinLock::ScopedLockType l(slotLock);
    String nm = f.getFileNameWithoutExtension(); int dup = 2, k = 0;
    while (k < (int)slots.size()) { if (slots[(size_t)k].name == nm) { nm = f.getFileNameWithoutExtension() + " " + String(dup++); k = 0; } else ++k; }
    slots.push_back({ nm, s, true, f.getFullPathName() });
    return (int)slots.size() - 1;
}

// ---------------- state + presets
std::unique_ptr<XmlElement> SynthZProcessor::makeXml() {
    auto xml = apvts.copyState().createXml();
    xml->setAttribute("soundName", soundName(selectedSound()));
    SpinLock::ScopedLockType l(slotLock);
    for (auto& s : slots) if (s.user) { auto* u = xml->createNewChildElement("USER"); u->setAttribute("path", s.path); u->setAttribute("root", s.smp->root); }
    return xml;
}
void SynthZProcessor::applyXml(const XmlElement& in) {
    XmlElement xml(in);
    std::vector<std::pair<String, double>> users;
    for (auto* c : xml.getChildWithTagNameIterator("USER")) users.push_back({ c->getStringAttribute("path"), c->getDoubleAttribute("root", -1.0) });
    xml.deleteAllChildElementsWithTagName("USER");
    const String nm = xml.getStringAttribute("soundName");
    apvts.replaceState(ValueTree::fromXml(xml));
    for (auto& u : users) { File f(u.first); if (f.existsAsFile()) addUserSound(f, u.second); }
    if (nm.isNotEmpty()) selectSoundByName(nm);
}
void SynthZProcessor::getStateInformation(MemoryBlock& d) { if (auto x = makeXml()) copyXmlToBinary(*x, d); }
void SynthZProcessor::setStateInformation(const void* d, int n) { if (auto x = getXmlFromBinary(d, n)) applyXml(*x); }

struct FactoryPreset { const char* name; const char* sound; float a, d, s, r; bool loop; float cut, res; int ft; float dt, dfb, dmix, rs, rd, rm; };
static const FactoryPreset kFactory[] = {
    { "Init",            "A",      4,    200, 1.0f,  150,  true, 20000, .15f, 0, 350, .35f, 0.00f, .6f, .5f, 0.00f },
    { "Soft Pad",        "A",    600,    500, 0.8f, 1800,  true,  5000, .15f, 0, 420, .35f, 0.12f, .8f, .5f, 0.35f },
    { "Deep Sub",        "Sub",    8,    300, 0.9f,  300,  true,   900, .20f, 0, 350, .35f, 0.00f, .5f, .5f, 0.00f },
    { "Lead Pluck",      "Lead",   2,    350, 0.2f,  250,  true,  7000, .35f, 0, 350, .40f, 0.25f, .5f, .5f, 0.15f },
    { "Drone Space",     "Drone",1500,   800, 1.0f, 3000,  true,  3000, .20f, 0, 500, .50f, 0.20f, .9f, .4f, 0.50f },
    { "Fencer Hit",      "Fencer", 1,    200, 0.0f,  200, false, 20000, .15f, 0, 250, .30f, 0.20f, .4f, .5f, 0.10f },
    { "Dark Bass",       "Bass",   3,    250, 0.9f,  200,  true,  1200, .30f, 0, 350, .35f, 0.00f, .5f, .5f, 0.00f },
};
File SynthZProcessor::presetDir() const { return File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("Veit SynthZ").getChildFile("Presets"); }
StringArray SynthZProcessor::presetNames() {
    StringArray a; for (auto& f : kFactory) a.add(f.name);
    auto files = presetDir().findChildFiles(File::findFiles, false, "*.vszpreset"); files.sort();
    for (auto& f : files) a.add(f.getFileNameWithoutExtension());
    return a;
}
void SynthZProcessor::loadPreset(int index) {
    const int nf = (int)(sizeof(kFactory) / sizeof(kFactory[0]));
    if (index < nf) {
        auto& f = kFactory[index];
        setParam("attack", f.a); setParam("decay", f.d); setParam("sustain", f.s); setParam("release", f.r); setParam("loop", f.loop ? 1.f : 0.f);
        setParam("cutoff", f.cut); setParam("reso", f.res); setParam("ftype", (float)f.ft);
        setParam("dtime", f.dt); setParam("dfb", f.dfb); setParam("dmix", f.dmix);
        setParam("rsize", f.rs); setParam("rdamp", f.rd); setParam("rmix", f.rm);
        setParam("tune", 0.f); selectSoundByName(f.sound); currentPresetName = f.name; return;
    }
    auto files = presetDir().findChildFiles(File::findFiles, false, "*.vszpreset"); files.sort();
    const int k = index - nf;
    if (k >= 0 && k < files.size()) if (auto x = parseXML(files[k])) { applyXml(*x); currentPresetName = files[k].getFileNameWithoutExtension(); }
}
bool SynthZProcessor::saveUserPreset(const String& name) {
    String safe = File::createLegalFileName(name.trim()); if (safe.isEmpty()) return false;
    auto dir = presetDir(); if (!dir.createDirectory()) return false;
    if (auto x = makeXml()) { currentPresetName = safe; return x->writeTo(dir.getChildFile(safe + ".vszpreset")); }
    return false;
}

AudioProcessorEditor* SynthZProcessor::createEditor() { return new SynthZEditor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SynthZProcessor(); }
