#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout FCDropProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    params.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { "interval", 1 }, "Interval",
        StringArray { "1", "2", "3", "4", "5", "6", "7", "OCT", "OCT DRY" }, 1));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "active", 1 }, "Effect On", true));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "momentary", 1 }, "Momentary", false));

    return { params.begin(), params.end() };
}

FCDropProcessor::FCDropProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FCDROP", createLayout())
{
    intervalParam = apvts.getRawParameterValue ("interval");
    activeParam   = apvts.getRawParameterValue ("active");
}

bool FCDropProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void FCDropProcessor::prepareToPlay (double sampleRate, int)
{
    for (auto& s : shifter)
        s.prepare (sampleRate);

    // El host compensa la latencia del phase vocoder
    setLatencySamples (shifter[0].getLatency());

    activeSm.reset (sampleRate, 0.015);
    activeSm.setCurrentAndTargetValue (activeParam->load() > 0.5f ? 1.0f : 0.0f);

    dryMixSm.reset (sampleRate, 0.03);
    dryMixSm.setCurrentAndTargetValue ((int) intervalParam->load() == 8 ? 1.0f : 0.0f);
}

void FCDropProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (buffer.getNumChannels(), 2);
    if (numChannels == 0)
        return;

    const int idx = juce::jlimit (0, numPositions - 1, (int) std::lround (intervalParam->load()));
    const float ratio = std::pow (2.0f, -(float) semitones[idx] / 12.0f);

    for (int ch = 0; ch < numChannels; ++ch)
        shifter[ch].setRatio (ratio);

    activeSm.setTargetValue (activeParam->load() > 0.5f ? 1.0f : 0.0f);
    dryMixSm.setTargetValue (idx == 8 ? 1.0f : 0.0f);   // OCT DRY = octava abajo + directo

    float* data[2] = { buffer.getWritePointer (0), numChannels > 1 ? buffer.getWritePointer (1) : nullptr };

    for (int i = 0; i < numSamples; ++i)
    {
        const float act = activeSm.getNextValue();
        const float mix = dryMixSm.getNextValue();

        // activo: efecto (+ directo si es OCT DRY). Apagado: directo, con el mismo retardo
        // para que el cambio de estado no genere saltos de fase.
        const float dryGain = (1.0f - act) + act * mix;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float wet = 0.0f, dry = 0.0f;
            shifter[ch].process (data[ch][i], wet, dry);
            data[ch][i] = wet * act + dry * dryGain;
        }
    }
}

juce::AudioProcessorEditor* FCDropProcessor::createEditor()
{
    return new FCDropEditor (*this);
}

void FCDropProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = std::unique_ptr<juce::XmlElement> (state.createXml()))
        copyXmlToBinary (*xml, destData);
}

void FCDropProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = std::unique_ptr<juce::XmlElement> (getXmlFromBinary (data, sizeInBytes)))
        if (xml->hasTagName (apvts.state.getType().toString()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FCDropProcessor();
}
