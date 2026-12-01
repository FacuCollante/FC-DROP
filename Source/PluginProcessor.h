#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include "PitchShifter.h"

class FCDropProcessor : public juce::AudioProcessor
{
public:
    FCDropProcessor();
    ~FCDropProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Posiciones de la perilla (igual que el DigiTech Drop): 1..7 semitonos, OCT, OCT DRY
    static constexpr int numPositions = 9;
    static constexpr int semitones[numPositions] = { 1, 2, 3, 4, 5, 6, 7, 12, 12 };

    juce::AudioProcessorValueTreeState apvts;

private:
    fcdrop::PitchShifter shifter[2];

    std::atomic<float>* intervalParam  = nullptr;
    std::atomic<float>* activeParam    = nullptr;

    juce::SmoothedValue<float> activeSm, dryMixSm;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FCDropProcessor)
};
