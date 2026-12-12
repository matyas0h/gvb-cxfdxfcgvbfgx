#include "PluginProcessor.h"

static const juce::StringArray kNoteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::AudioProcessorValueTreeState::ParameterLayout PitchcraftProcessor::createLayout() {
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID { "key", 1 }, "Key", kNoteNames, 0));
    p.push_back(std::make_unique<AudioParameterChoice>(ParameterID { "scale", 1 }, "Scale",
        StringArray { "Chromatic", "Major", "Minor", "Harmonic Minor", "Major Pentatonic", "Minor Pentatonic", "Custom (note toggles)" }, 0));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID { "retune", 1 }, "Retune Speed",
        NormalisableRange<float>(0.f, 400.f, 0.1f, 0.4f), 20.f, AudioParameterFloatAttributes().withLabel("ms")));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID { "flex", 1 }, "Flex-Tune",
        NormalisableRange<float>(0.f, 100.f, 0.1f), 0.f, AudioParameterFloatAttributes().withLabel("cents")));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID { "amount", 1 }, "Amount",
        NormalisableRange<float>(0.f, 100.f, 0.1f), 100.f, AudioParameterFloatAttributes().withLabel("%")));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID { "mix", 1 }, "Mix",
        NormalisableRange<float>(0.f, 100.f, 0.1f), 100.f, AudioParameterFloatAttributes().withLabel("%")));
    p.push_back(std::make_unique<AudioParameterFloat>(ParameterID { "refA", 1 }, "Reference A",
        NormalisableRange<float>(415.f, 466.f, 0.1f), 440.f, AudioParameterFloatAttributes().withLabel("Hz")));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { "midi", 1 }, "MIDI Target Mode", false));
    for (int i = 0; i < 12; ++i)
        p.push_back(std::make_unique<AudioParameterBool>(ParameterID { "note" + String(i), 1 }, "Custom Note " + kNoteNames[i], true));
    return { p.begin(), p.end() };
}

PitchcraftProcessor::PitchcraftProcessor()
    : AudioProcessor(BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout()) {}

bool PitchcraftProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo()) && out == l.getMainInputChannelSet();
}

void PitchcraftProcessor::prepareToPlay(double sr, int) {
    core.prepare(sr, std::max(1, getTotalNumOutputChannels()));
    setLatencySamples(core.latencySamples());
    heldNotes.fill(0);
}

void PitchcraftProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear(c, 0, buffer.getNumSamples());

    for (const auto meta : midi) {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) ++heldNotes[(size_t) m.getNoteNumber()];
        else if (m.isNoteOff()) { auto& n = heldNotes[(size_t) m.getNoteNumber()]; n = std::max(0, n - 1); }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) heldNotes.fill(0);
    }

    pitchcraft::Params p;
    p.key = (int) apvts.getRawParameterValue("key")->load();
    p.scale = (int) apvts.getRawParameterValue("scale")->load();
    p.retuneMs = apvts.getRawParameterValue("retune")->load();
    p.flexCents = apvts.getRawParameterValue("flex")->load();
    p.amount = apvts.getRawParameterValue("amount")->load() * 0.01f;
    p.mix = apvts.getRawParameterValue("mix")->load() * 0.01f;
    p.refA = apvts.getRawParameterValue("refA")->load();
    p.useMidi = apvts.getRawParameterValue("midi")->load() > 0.5f;
    p.customMask = 0;
    for (int i = 0; i < 12; ++i)
        if (apvts.getRawParameterValue("note" + juce::String(i))->load() > 0.5f) p.customMask |= 1u << i;
    p.midiMask = 0;
    for (int n = 0; n < 128; ++n) if (heldNotes[(size_t) n] > 0) p.midiMask |= 1u << (n % 12);

    const int nch = std::min(buffer.getNumChannels(), getTotalNumOutputChannels());
    core.process(buffer.getArrayOfWritePointers(), nch, buffer.getNumSamples(), p);
}

juce::AudioProcessorEditor* PitchcraftProcessor::createEditor() { return new juce::GenericAudioProcessorEditor(*this); }

void PitchcraftProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}
void PitchcraftProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PitchcraftProcessor(); }
