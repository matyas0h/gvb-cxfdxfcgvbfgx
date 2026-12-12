#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "AutoTuneCore.h"

class PitchcraftProcessor : public juce::AudioProcessor {
public:
    PitchcraftProcessor();
    ~PitchcraftProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Pitchcraft"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    pitchcraft::AutoTuneCore core;
    std::array<int, 128> heldNotes {};   // note-on counts, so overlapping note-ons release correctly
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PitchcraftProcessor)
};
