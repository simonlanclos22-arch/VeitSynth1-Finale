// Veit SynthZ UI: dark hardware-style panels, preset bar, sound selector + waveform, ADSR, filter, delay, reverb, keyboard.
#pragma once
#include "PluginProcessor.h"

namespace ui {
const juce::Colour bg{0xff17191d}, panel{0xff24272c}, panelEdge{0xff383c43}, text{0xffd5d9df}, dim{0xff8b919a}, accent{0xff8be04e}, knobBody{0xff2f3339};
}

struct SynthLook : public juce::LookAndFeel_V4 {
    SynthLook() {
        using namespace ui;
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff1d1f23)); setColour(juce::ComboBox::textColourId, text);
        setColour(juce::ComboBox::outlineColourId, panelEdge); setColour(juce::ComboBox::arrowColourId, accent);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1d1f23)); setColour(juce::PopupMenu::textColourId, text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha(.35f));
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff30343a)); setColour(juce::TextButton::textColourOffId, text);
        setColour(juce::Slider::textBoxTextColourId, dim); setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::ToggleButton::textColourId, text); setColour(juce::ToggleButton::tickColourId, accent);
        setColour(juce::Label::textColourId, dim);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        auto r = juce::Rectangle<float>((float)x, (float)y, (float)w, (float)h).reduced(5.f);
        float d = juce::jmin(r.getWidth(), r.getHeight()), rad = d * 0.5f; auto c = r.getCentre();
        g.setColour(juce::Colours::black.withAlpha(.5f)); g.fillEllipse(c.x - rad + 1, c.y - rad + 3, d, d);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3d424a), c.x, c.y - rad, juce::Colour(0xff23262b), c.x, c.y + rad, false));
        g.fillEllipse(c.x - rad * .78f, c.y - rad * .78f, d * .78f, d * .78f);
        juce::Path track, val; float ar = rad * .93f;
        track.addCentredArc(c.x, c.y, ar, ar, 0, a0, a1, true);
        g.setColour(juce::Colour(0xff111316)); g.strokePath(track, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        float ang = a0 + pos * (a1 - a0); val.addCentredArc(c.x, c.y, ar, ar, 0, a0, ang, true);
        g.setColour(ui::accent); g.strokePath(val, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path tick; tick.addRoundedRectangle(-1.5f, -rad * .72f, 3.f, rad * .36f, 1.f);
        g.setColour(juce::Colours::white); g.fillPath(tick, juce::AffineTransform::rotation(ang).translated(c.x, c.y));
    }
    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override {
        float cx = x + w * 0.5f; g.setColour(juce::Colour(0xff0f1113)); g.fillRoundedRectangle(cx - 3, (float)y + 4, 6, (float)h - 8, 3.f);
        g.setColour(ui::accent.withAlpha(.55f)); g.fillRoundedRectangle(cx - 3, pos, 6, (float)(y + h - 4) - pos, 3.f);
        juce::Rectangle<float> t(cx - 11, pos - 6, 22, 12); g.setColour(juce::Colour(0xff4a4f58)); g.fillRoundedRectangle(t, 3.f);
        g.setColour(juce::Colours::white.withAlpha(.8f)); g.fillRect(t.getX() + 3, t.getCentreY() - .75f, t.getWidth() - 6, 1.5f);
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::Font(juce::FontOptions(14.f)); }
};

class KeyboardView : public juce::Component, private juce::MidiKeyboardState::Listener, private juce::AsyncUpdater {
public:
    explicit KeyboardView(juce::MidiKeyboardState& s) : st(s) { st.addListener(this); }
    ~KeyboardView() override { st.removeListener(this); cancelPendingUpdate(); }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colours::black);
        const float kw = whiteW();
        for (int n = lo; n <= hi; ++n) if (!isBlack(n)) {
            auto r = keyRect(n); bool on = st.isNoteOn(1, n);
            g.setColour(on ? ui::accent : juce::Colour(0xffe9ebee)); g.fillRect(r.reduced(.5f, 0));
            g.setColour(juce::Colour(0xff9aa0a8)); g.drawRect(r, 1.f);
            if (n % 12 == 0) { g.setColour(juce::Colours::black.withAlpha(.55f)); g.setFont(juce::FontOptions(10.f));
                g.drawText("C" + juce::String(n / 12 - 1), r.withTrimmedTop(r.getHeight() - 16), juce::Justification::centred); }
        }
        for (int n = lo; n <= hi; ++n) if (isBlack(n)) {
            auto r = keyRect(n); bool on = st.isNoteOn(1, n);
            g.setColour(on ? ui::accent.darker(.2f) : juce::Colour(0xff15171a)); g.fillRect(r);
            g.setColour(juce::Colours::white.withAlpha(.12f)); g.fillRect(r.reduced(2, 0).withHeight(3));
        }
        (void)kw;
    }
    void mouseDown(const juce::MouseEvent& e) override { press(noteAt(e.position)); }
    void mouseDrag(const juce::MouseEvent& e) override { int n = noteAt(e.position); if (n != held) press(n); }
    void mouseUp(const juce::MouseEvent&) override { release(); }
private:
    static constexpr int lo = 36, hi = 96;
    juce::MidiKeyboardState& st; int held = -1;
    static bool isBlack(int n) { int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
    int whiteIndex(int n) const { int c = 0; for (int i = lo; i < n; ++i) if (!isBlack(i)) ++c; return c; }
    float whiteW() const { int nw = 0; for (int i = lo; i <= hi; ++i) if (!isBlack(i)) ++nw; return (float)getWidth() / (float)nw; }
    juce::Rectangle<float> keyRect(int n) const {
        float kw = whiteW(), H = (float)getHeight();
        if (!isBlack(n)) return { whiteIndex(n) * kw, 0, kw, H };
        float bw = kw * .62f; return { whiteIndex(n) * kw - bw * .5f, 0, bw, H * .62f };
    }
    int noteAt(juce::Point<float> p) const {
        for (int n = lo; n <= hi; ++n) if (isBlack(n) && keyRect(n).contains(p)) return n;
        for (int n = lo; n <= hi; ++n) if (!isBlack(n) && keyRect(n).contains(p)) return n;
        return -1;
    }
    void press(int n) { release(); if (n >= 0) { held = n; st.noteOn(1, n, 0.8f); } }
    void release() { if (held >= 0) { st.noteOff(1, held, 0.f); held = -1; } }
    void handleNoteOn(juce::MidiKeyboardState*, int, int, float) override { triggerAsyncUpdate(); }
    void handleNoteOff(juce::MidiKeyboardState*, int, int, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override { repaint(); }
};

class SynthZEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit SynthZEditor(SynthZProcessor& p) : AudioProcessorEditor(p), proc(p), apvts(p.apvts), keys(p.keyboardState) {
        setLookAndFeel(&look); setSize(940, 600);
        knob(kGain, "gain", "Gain", " dB"); knob(kTune, "tune", "Tune", " ct");
        knob(kCut, "cutoff", "Cutoff", " Hz"); knob(kRes, "reso", "Resonance", "");
        knob(kDT, "dtime", "Time", " ms"); knob(kDF, "dfb", "Feedback", ""); knob(kDM, "dmix", "Mix", "");
        knob(kRS, "rsize", "Size", ""); knob(kRD, "rdamp", "Damping", ""); knob(kRM, "rmix", "Mix", "");
        const char* ad[] = { "attack", "decay", "sustain", "release" }; const char* al[] = { "A", "D", "S", "R" };
        for (int i = 0; i < 4; ++i) {
            auto& s = env[i]; s.setSliderStyle(juce::Slider::LinearVertical); s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 16);
            addAndMakeVisible(s); envA[i] = std::make_unique<SA>(apvts, ad[i], s);
            envL[i].setText(al[i], juce::dontSendNotification); envL[i].setJustificationType(juce::Justification::centred); addAndMakeVisible(envL[i]);
        }
        filterType.addItemList({ "Low Pass", "High Pass", "Band Pass" }, 1); addAndMakeVisible(filterType);
        ftA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, "ftype", filterType);
        loop.setButtonText("Loop long notes"); addAndMakeVisible(loop); loopA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, "loop", loop);

        // sound selector
        prevS.setButtonText("<"); nextS.setButtonText(">"); loadBtn.setButtonText("Load Sound...");
        prevS.onClick = [this] { proc.selectSound((proc.selectedSound() + proc.numSounds() - 1) % juce::jmax(1, proc.numSounds())); };
        nextS.onClick = [this] { proc.selectSound((proc.selectedSound() + 1) % juce::jmax(1, proc.numSounds())); };
        loadBtn.onClick = [this] { chooseSounds(); };
        for (auto* b : { &prevS, &nextS, &loadBtn }) addAndMakeVisible(b);
        soundName.setJustificationType(juce::Justification::centred); soundName.setColour(juce::Label::textColourId, ui::text);
        soundName.setFont(juce::FontOptions(16.f, juce::Font::bold)); addAndMakeVisible(soundName);
        rootSl.setSliderStyle(juce::Slider::LinearHorizontal); rootSl.setRange(0, 127, 1); rootSl.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 18);
        rootSl.textFromValueFunction = [](double v) { return juce::MidiMessage::getMidiNoteName((int)v, true, true, 3); };
        rootSl.onValueChange = [this] { if (proc.isUserSound(shown)) proc.setSoundRoot(shown, rootSl.getValue()); };
        addAndMakeVisible(rootSl); rootLbl.setText("Root key", juce::dontSendNotification); addAndMakeVisible(rootLbl);

        // presets
        prevP.setButtonText("<"); nextP.setButtonText(">"); saveP.setButtonText("Save");
        prevP.onClick = [this] { stepPreset(-1); }; nextP.onClick = [this] { stepPreset(1); }; saveP.onClick = [this] { askSave(); };
        presets.onChange = [this] { if (!updating && presets.getSelectedItemIndex() >= 0) { proc.loadPreset(presets.getSelectedItemIndex()); } };
        for (auto* b : { &prevP, &nextP, &saveP }) addAndMakeVisible(b);
        addAndMakeVisible(presets); refreshPresets(); addAndMakeVisible(keys);
        startTimerHz(15);
    }
    ~SynthZEditor() override { stopTimer(); setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        g.fillAll(ui::bg);
        g.setColour(ui::text); g.setFont(juce::FontOptions(24.f, juce::Font::bold)); g.drawText("Veit SynthZ", 16, 8, 200, 32, juce::Justification::left);
        section(g, soundR, "SOUND"); section(g, envR, "AMP ENVELOPE"); section(g, filtR, "FILTER");
        section(g, delR, "DELAY"); section(g, revR, "REVERB"); section(g, mastR, "MASTER");
        // waveform
        auto w = waveR.toFloat(); g.setColour(juce::Colour(0xff0f1113)); g.fillRoundedRectangle(w, 4.f);
        auto s = proc.soundAt(shown);
        if (s && s->frames() > 0) {
            const int N = s->frames(), W = (int)w.getWidth() - 8; const float mid = w.getCentreY(), amp = w.getHeight() * .45f;
            if (s->loopEnd > s->loopStart) { g.setColour(ui::accent.withAlpha(.1f));
                g.fillRect(w.getX() + 4 + (float)W * s->loopStart / N, w.getY() + 2, (float)W * (s->loopEnd - s->loopStart) / N, w.getHeight() - 4); }
            juce::Path pth;
            for (int x = 0; x < W; ++x) {
                int a = (int)((int64_t)x * N / W), b = std::max(a + 1, (int)((int64_t)(x + 1) * N / W)); float mn = 0, mx = 0;
                for (int i = a; i < b && i < N; ++i) { mn = std::min(mn, s->L[(size_t)i]); mx = std::max(mx, s->L[(size_t)i]); }
                pth.addLineSegment({ w.getX() + 4 + x, mid - mx * amp, w.getX() + 4 + x, mid - mn * amp - 1 }, 1.f);
            }
            g.setColour(ui::accent); g.strokePath(pth, juce::PathStrokeType(1.f));
        }
    }
    void resized() override {
        auto a = getLocalBounds().reduced(12);
        auto top = a.removeFromTop(34); top.removeFromLeft(210);
        loadBtn.setBounds(top.removeFromRight(120).reduced(0, 3)); top.removeFromRight(10);
        saveP.setBounds(top.removeFromRight(60).reduced(0, 3)); nextP.setBounds(top.removeFromRight(30).reduced(0, 3));
        prevP.setBounds(top.removeFromLeft(30).reduced(0, 3)); presets.setBounds(top.reduced(4, 3));
        a.removeFromTop(8);
        auto r1 = a.removeFromTop(210); soundR = r1.removeFromLeft(380); r1.removeFromLeft(8); envR = r1.removeFromLeft(240); r1.removeFromLeft(8); filtR = r1;
        a.removeFromTop(8); auto r2 = a.removeFromTop(150);
        delR = r2.removeFromLeft(300); r2.removeFromLeft(8); revR = r2.removeFromLeft(300); r2.removeFromLeft(8); mastR = r2;
        a.removeFromTop(8); keys.setBounds(a.removeFromTop(120));
        // sound panel
        auto s = soundR.reduced(10); s.removeFromTop(22);
        auto sel = s.removeFromTop(28); prevS.setBounds(sel.removeFromLeft(30)); nextS.setBounds(sel.removeFromRight(30)); soundName.setBounds(sel);
        s.removeFromTop(6); waveR = s.removeFromTop(86); s.removeFromTop(8);
        auto rr = s.removeFromTop(24); rootLbl.setBounds(rr.removeFromLeft(70)); rootSl.setBounds(rr);
        // env panel
        auto e = envR.reduced(10); e.removeFromTop(22); int ew = e.getWidth() / 4;
        for (int i = 0; i < 4; ++i) { auto c = e.removeFromLeft(ew); envL[i].setBounds(c.removeFromTop(16)); env[i].setBounds(c); }
        // filter panel
        auto f = filtR.reduced(10); f.removeFromTop(22); filterType.setBounds(f.removeFromTop(26).reduced(30, 0)); f.removeFromTop(4);
        place({ &kCut, &kRes }, f);
        { auto d = delR.reduced(10); d.removeFromTop(22); place({ &kDT, &kDF, &kDM }, d); }
        { auto d = revR.reduced(10); d.removeFromTop(22); place({ &kRS, &kRD, &kRM }, d); }
        { auto m = mastR.reduced(10); m.removeFromTop(22); loop.setBounds(m.removeFromBottom(24)); place({ &kGain, &kTune }, m); }
    }
private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> a; };
    void knob(Knob& k, const char* id, const char* label, const char* suffix) {
        k.s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag); k.s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 74, 16);
        k.s.setTextValueSuffix(suffix); k.s.setRotaryParameters(juce::degreesToRadians(225.f), juce::degreesToRadians(495.f), true);
        addAndMakeVisible(k.s); k.a = std::make_unique<SA>(apvts, id, k.s);
        k.l.setText(label, juce::dontSendNotification); k.l.setJustificationType(juce::Justification::centred); addAndMakeVisible(k.l);
    }
    void place(std::initializer_list<Knob*> ks, juce::Rectangle<int> r) {
        int w = r.getWidth() / (int)ks.size();
        for (auto* k : ks) { auto c = r.removeFromLeft(w); k->l.setBounds(c.removeFromTop(16)); k->s.setBounds(c); }
    }
    void section(juce::Graphics& g, juce::Rectangle<int> r, const char* title) {
        auto f = r.toFloat(); g.setColour(ui::panel); g.fillRoundedRectangle(f, 6.f);
        g.setColour(ui::panelEdge); g.drawRoundedRectangle(f.reduced(.5f), 6.f, 1.f);
        g.setColour(ui::dim); g.setFont(juce::FontOptions(12.f, juce::Font::bold)); g.drawText(title, r.withHeight(24), juce::Justification::centred);
        g.setColour(ui::panelEdge); g.drawHorizontalLine(r.getY() + 24, f.getX() + 8, f.getRight() - 8);
    }
    void chooseSounds() {
        chooser = std::make_unique<juce::FileChooser>("Load sounds (FLAC, MP3, WAV, OGG, AIFF)", juce::File::getSpecialLocation(juce::File::userMusicDirectory), "*.flac;*.mp3;*.wav;*.ogg;*.aif;*.aiff");
        juce::Component::SafePointer<SynthZEditor> me(this);
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
            [me](const juce::FileChooser& fc) {
                if (!me) return; int last = -1, failed = 0;
                for (auto& f : fc.getResults()) { int i = me->proc.addUserSound(f); if (i >= 0) last = i; else ++failed; }
                if (last >= 0) me->proc.selectSound(last);
                if (failed) juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Veit SynthZ", juce::String(failed) + " file(s) could not be loaded (unsupported or too short, or the sound list is full).");
            });
    }
    void askSave() {
        auto* w = new juce::AlertWindow("Save preset", "Name your preset (saved in Documents/Veit SynthZ/Presets):", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor("name", proc.currentPresetName); w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey)); w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        juce::Component::SafePointer<SynthZEditor> me(this);
        w->enterModalState(true, juce::ModalCallbackFunction::create([me, w](int r) {
            if (r == 1 && me) { me->proc.saveUserPreset(w->getTextEditorContents("name")); me->refreshPresets(); }
            delete w; }), false);
    }
    void refreshPresets() {
        updating = true; presets.clear(juce::dontSendNotification); auto n = proc.presetNames(); presets.addItemList(n, 1);
        int idx = n.indexOf(proc.currentPresetName); if (idx >= 0) presets.setSelectedItemIndex(idx, juce::dontSendNotification); else presets.setText(proc.currentPresetName, juce::dontSendNotification);
        updating = false;
    }
    void stepPreset(int d) { int n = presets.getNumItems(); if (n <= 0) return; int i = (juce::jmax(0, presets.getSelectedItemIndex()) + d + n) % n; presets.setSelectedItemIndex(i); }
    void timerCallback() override {
        int sel = proc.selectedSound();
        if (sel != shown || proc.numSounds() != count) { shown = sel; count = proc.numSounds(); soundName.setText(proc.soundName(sel), juce::dontSendNotification); repaint(waveR.expanded(10)); updateRoot(); }
        if (presets.getText() != proc.currentPresetName && !presets.isPopupActive()) refreshPresets();
    }
    void updateRoot() {
        bool u = proc.isUserSound(shown); rootSl.setEnabled(u);
        if (auto s = proc.soundAt(shown)) rootSl.setValue(juce::roundToInt(s->root), juce::dontSendNotification);
        rootLbl.setText(u ? "Root key" : "Root key (fixed)", juce::dontSendNotification);
    }
    SynthZProcessor& proc; juce::AudioProcessorValueTreeState& apvts; SynthLook look;
    Knob kGain, kTune, kCut, kRes, kDT, kDF, kDM, kRS, kRD, kRM;
    juce::Slider env[4]; juce::Label envL[4]; std::unique_ptr<SA> envA[4];
    juce::ComboBox filterType, presets; std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> ftA;
    juce::ToggleButton loop; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> loopA;
    juce::TextButton prevS, nextS, loadBtn, prevP, nextP, saveP; juce::Label soundName, rootLbl; juce::Slider rootSl;
    KeyboardView keys; std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> soundR, envR, filtR, delR, revR, mastR, waveR; int shown = -1, count = -1; bool updating = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SynthZEditor)
};
