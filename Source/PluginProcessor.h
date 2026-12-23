#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <memory>
#include "PhysicalModel.h"

class PhysicalModelAudioProcessor final : public juce::AudioProcessor
{
public:
    static constexpr int maxPolyphony = 4;

    PhysicalModelAudioProcessor();
    ~PhysicalModelAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    struct VoiceSlot
    {
        bool active = false;
        int midiNote = -1;
        int renderedSamples = 0;
        float velocity = 1.0f;
        std::unique_ptr<MembraneModel> model;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void noteOn(int midiNoteNumber, float velocity);
    void noteOff(int midiNoteNumber);
    int allocateVoiceSlot();

    std::atomic<float>* stiffnessParam = nullptr;
    std::atomic<float>* dampingParam = nullptr;
    std::atomic<float>* thicknessParam = nullptr;
    std::atomic<float>* materialParam = nullptr;
    std::atomic<float>* volumeParam = nullptr;

    double currentSampleRate = 44100.0;
    int voiceCursor = 0;
    VoiceSlot voices[maxPolyphony];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhysicalModelAudioProcessor)
};
