#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <memory>
#include <vector>
#include "SamplerCore.h"
#include "SampleMap.h"

struct SoundSlot { juce::String name; std::shared_ptr<veit::Sample> smp; bool user = false; juce::String path; };

class SynthZProcessor : public juce::AudioProcessor {
public:
    static constexpr int kMaxSlots = 64;
    SynthZProcessor();
    const juce::String getName() const override { return "Veit SynthZ"; }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // sounds
    int numSounds() const;
    juce::String soundName(int i) const;
    std::shared_ptr<veit::Sample> soundAt(int i) const;
    bool isUserSound(int i) const;
    int addUserSound(const juce::File& file, double rootOverride = -1.0);   // FLAC / MP3 / WAV / OGG / AIFF; returns slot or -1
    void setSoundRoot(int slot, double midiNote);
    int selectedSound() const;
    void selectSound(int slot);
    void selectSoundByName(const juce::String& name);
    // presets
    juce::File presetDir() const;
    juce::StringArray presetNames();          // factory first, then user files
    void loadPreset(int index);
    bool saveUserPreset(const juce::String& name);
    juce::String currentPresetName;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    std::unique_ptr<juce::XmlElement> makeXml();
    void applyXml(const juce::XmlElement&);
    void setParam(const juce::String& id, float plainValue);

    juce::AudioFormatManager formats;
    mutable juce::SpinLock slotLock;
    std::vector<SoundSlot> slots;
    std::array<veit::Voice, 16> voices; size_t nextSteal = 0;

    struct SVF { float s1 = 0, s2 = 0; };
    SVF svf[2];
    std::vector<float> dBuf[2]; int dPos = 0; float dSmooth = 0; float dLp[2] = { 0, 0 };
    juce::Reverb reverb;
    double sr = 44100;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SynthZProcessor)
};
