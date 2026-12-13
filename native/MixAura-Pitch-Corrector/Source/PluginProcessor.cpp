#include "PluginProcessor.h"

MixAuraPitchCorrectAudioProcessor::MixAuraPitchCorrectAudioProcessor()
    : juce::AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "MixAuraPitchCorrectState", createParameterLayout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout
MixAuraPitchCorrectAudioProcessor::createParameterLayout() {
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;
    params.push_back(std::make_unique<AudioParameterInt>("tonic", "Key", 0, 11, 9));
    params.push_back(std::make_unique<AudioParameterChoice>(
        "scale", "Scale", StringArray{"Chromatic", "Major", "Natural Minor"}, 2));
    params.push_back(std::make_unique<AudioParameterFloat>(
        "amount", "Correction Amount", NormalisableRange<float>(0.0f, 1.0f, 0.001f), 1.0f));
    params.push_back(std::make_unique<AudioParameterFloat>(
        "retune", "Transition", NormalisableRange<float>(5.0f, 500.0f, 1.0f), 65.0f));
    params.push_back(std::make_unique<AudioParameterBool>("enabled", "Correction Enabled", true));
    return {params.begin(), params.end()};
}

void MixAuraPitchCorrectAudioProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) {
    const int channels = juce::jlimit(1, 2, getTotalNumOutputChannels());
    scratch_.setSize(channels, maximumExpectedSamplesPerBlock, false, false, true);
    engine_.prepare(sampleRate, maximumExpectedSamplesPerBlock, channels);
    setLatencySamples(engine_.latencySamples());
}

void MixAuraPitchCorrectAudioProcessor::releaseResources() {
    scratch_.setSize(0, 0);
}

bool MixAuraPitchCorrectAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto output = layouts.getMainOutputChannelSet();
    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;
    return output == layouts.getMainInputChannelSet();
}

void MixAuraPitchCorrectAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                                       juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int channels = juce::jmin(2, buffer.getNumChannels());
    const int samples = buffer.getNumSamples();
    if (channels == 0 || samples == 0 || scratch_.getNumSamples() == 0) return;

    mixaura::pitch::Settings settings;
    settings.tonic = static_cast<int>(parameters.getRawParameterValue("tonic")->load());
    const int scaleChoice = static_cast<int>(parameters.getRawParameterValue("scale")->load());
    settings.scale = scaleChoice == 1 ? mixaura::pitch::Scale::Major
                    : scaleChoice == 2 ? mixaura::pitch::Scale::NaturalMinor
                                       : mixaura::pitch::Scale::Chromatic;
    settings.correctionAmount = parameters.getRawParameterValue("amount")->load();
    settings.retuneMs = parameters.getRawParameterValue("retune")->load();
    settings.enabled = parameters.getRawParameterValue("enabled")->load() > 0.5f;
    engine_.setSettings(settings);

    const int chunkCapacity = scratch_.getNumSamples();
    for (int offset = 0; offset < samples; offset += chunkCapacity) {
        const int chunk = juce::jmin(chunkCapacity, samples - offset);
        const float* inputs[2] = {nullptr, nullptr};
        float* outputs[2] = {nullptr, nullptr};
        for (int c = 0; c < channels; ++c) {
            inputs[c] = buffer.getReadPointer(c, offset);
            outputs[c] = scratch_.getWritePointer(c);
        }
        engine_.process(inputs, outputs, chunk);
        for (int c = 0; c < channels; ++c)
            buffer.copyFrom(c, offset, scratch_, c, 0, chunk);
    }
}

juce::AudioProcessorEditor* MixAuraPitchCorrectAudioProcessor::createEditor() {
    return new juce::GenericAudioProcessorEditor(*this);
}

void MixAuraPitchCorrectAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MixAuraPitchCorrectAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new MixAuraPitchCorrectAudioProcessor();
}
