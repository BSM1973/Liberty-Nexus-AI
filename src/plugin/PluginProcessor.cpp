#include "PluginProcessor.h"
#include "PluginEditor.h"
NexusProcessor::NexusProcessor()
    : juce::AudioProcessor(juce::AudioProcessor::BusesProperties()
          .withInput("Input", juce::AudioChannelSet::stereo(), true)
          .withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
void NexusProcessor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        audio.clear(ch, 0, audio.getNumSamples());
    // Pass-through only. Never invoke inference, locks, heap allocations or network I/O on audio thread.
}
juce::AudioProcessorEditor* NexusProcessor::createEditor() { return new NexusEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NexusProcessor(); }
