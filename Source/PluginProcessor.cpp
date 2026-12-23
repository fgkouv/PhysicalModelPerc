#include "PluginProcessor.h"
#include "PluginEditor.h"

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
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 50.0f));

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
    for (auto& v : voices)
    {
        v.active = false;
        v.midiNote = -1;
        v.renderedSamples = 0;
        v.model.reset();
    }
}

void PhysicalModelAudioProcessor::releaseResources()
{
    for (auto& v : voices)
    {
        v.active = false;
        v.model.reset();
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
    const int slot = allocateVoiceSlot();
    auto& voice = voices[slot];

    MembraneModel::Params p;
    p.sampleRate  = currentSampleRate;
    p.midiNote    = midiNoteNumber;
    p.stiffness01 = stiffnessParam->load(std::memory_order_relaxed);
    p.damping01   = dampingParam->load(std::memory_order_relaxed);
    p.thickness   = thicknessParam->load(std::memory_order_relaxed);
    p.materialId  = static_cast<int>(std::lround(materialParam->load(std::memory_order_relaxed))) + 1;

    voice.model = std::make_unique<MembraneModel>(p);
    voice.midiNote = midiNoteNumber;
    voice.velocity = juce::jlimit(0.05f, 1.0f, velocity);
    voice.renderedSamples = 0;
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

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn() && msg.getVelocity() > 0)
            noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff() || (msg.isNoteOn() && msg.getVelocity() == 0))
            noteOff(msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            releaseResources();
    }

    if (numChannels == 0 || numSamples == 0)
        return;

    const float masterGain = volumeParam->load(std::memory_order_relaxed) / 100.0f;
    float* outL = buffer.getWritePointer(0);
    float* outR = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;

    for (auto& v : voices)
    {
        if (!v.active || v.model == nullptr)
            continue;

        const float voiceGain = masterGain * v.velocity;
        for (int i = 0; i < numSamples; ++i)
        {
            const float s = v.model->renderSample() * voiceGain;
            outL[i] += s;
            if (outR != nullptr)
                outR[i] += s;

            ++v.renderedSamples;
            if (v.model->isFinished(v.renderedSamples))
            {
                v.active = false;
                v.model.reset();
                break;
            }
        }
    }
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
