#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <array>
#include <cmath>

PhysicalModelAudioProcessor::PhysicalModelAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "PARAMS", createParameterLayout())
{
    stiffnessParam = apvts.getRawParameterValue("stiffness");
    dampingParam   = apvts.getRawParameterValue("damping");
    thicknessParam = apvts.getRawParameterValue("thickness");
    materialParam  = apvts.getRawParameterValue("material");
    volumeParam    = apvts.getRawParameterValue("volume");
}

juce::AudioProcessorValueTreeState::ParameterLayout PhysicalModelAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "stiffness", 1 }, "Stiffness",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "damping", 1 }, "Damping",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.1f));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "thickness", 1 }, "Thickness",
        juce::NormalisableRange<float>(0.05f, 0.1f, 0.0005f), 0.05f));

    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "material", 1 }, "Material",
        juce::StringArray{ "Bright metallic", "Dark woody" }, 0));

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "volume", 1 }, "Master Volume",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.1f, 0.5f), 50.0f));

    return layout;
}

bool PhysicalModelAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    return mainOut == juce::AudioChannelSet::mono() || mainOut == juce::AudioChannelSet::stereo();
}

void PhysicalModelAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    releaseResources();
}

void PhysicalModelAudioProcessor::releaseResources()
{
    // noteOn() rebuilds and clears a model, so marking the voice free is enough.
    for (auto& v : voices)
    {
        v.active = false;
        v.midiNote = -1;
    }
}

int PhysicalModelAudioProcessor::allocateVoiceSlot()
{
    for (int i = 0; i < maxPolyphony; ++i)
        if (!voices[i].active)
            return i;

    const int slot = voiceCursor;
    voiceCursor = (voiceCursor + 1) % maxPolyphony;
    return slot;
}

void PhysicalModelAudioProcessor::noteOn(int midiNoteNumber, float velocity)
{
    auto& voice = voices[allocateVoiceSlot()];

    MembraneModel::Params p;
    p.sampleRate  = currentSampleRate;
    p.midiNote    = midiNoteNumber;
    p.stiffness01 = stiffnessParam->load(std::memory_order_relaxed);
    p.damping01   = dampingParam->load(std::memory_order_relaxed);
    p.thickness   = thicknessParam->load(std::memory_order_relaxed);
    p.materialId  = static_cast<int>(std::lround(materialParam->load(std::memory_order_relaxed))) + 1;

    voice.model.noteOn(p); // no heap allocation
    voice.midiNote = midiNoteNumber;
    voice.velocity = juce::jlimit(0.05f, 1.0f, velocity);
    voice.active = true;
}

void PhysicalModelAudioProcessor::noteOff(int midiNoteNumber)
{
    for (auto& v : voices)
        if (v.active && v.midiNote == midiNoteNumber)
            v.midiNote = -1; // let modal tail decay naturally
}

void PhysicalModelAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                              juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    const float masterGain = volumeParam->load(std::memory_order_relaxed) / 100.0f;
    float* outL = numChannels > 0 ? buffer.getWritePointer(0) : nullptr;

    // Renders every active voice over [start, end) into the first channel.
    auto render = [&](int start, int end)
    {
        if (outL == nullptr)
            return;

        std::array<float, 256> scratch;

        for (auto& v : voices)
        {
            if (!v.active)
                continue;

            const float voiceGain = masterGain * v.velocity;

            for (int pos = start; pos < end && v.active;)
            {
                const int num = std::min(end - pos, static_cast<int>(scratch.size()));
                std::fill_n(scratch.begin(), num, 0.0f);

                const int produced = v.model.renderBlock(scratch.data(), num);
                juce::FloatVectorOperations::addWithMultiply(outL + pos, scratch.data(),
                                                             voiceGain, produced);
                pos += num;

                if (v.model.isFinished())
                    v.active = false;
            }
        }
    };

    // Split the block at each MIDI event so notes start on the right sample.
    int rendered = 0;

    for (const auto metadata : midiMessages)
    {
        const int eventPos = juce::jlimit(rendered, numSamples, metadata.samplePosition);
        render(rendered, eventPos);
        rendered = eventPos;

        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
            noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            noteOff(msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            releaseResources();
    }

    render(rendered, numSamples);

    // The model is mono: copy it to the other channel(s).
    for (int ch = 1; ch < numChannels; ++ch)
        buffer.copyFrom(ch, 0, buffer, 0, 0, numSamples);
}

juce::AudioProcessorEditor* PhysicalModelAudioProcessor::createEditor()
{
    return new PhysicalModelAudioProcessorEditor(*this);
}

void PhysicalModelAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    if (const auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void PhysicalModelAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PhysicalModelAudioProcessor();
}
