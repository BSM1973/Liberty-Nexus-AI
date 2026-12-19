#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
class NexusEditor final : public juce::AudioProcessorEditor {
public:
    explicit NexusEditor(NexusProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    juce::ComboBox language_;
    juce::Label title_, subtitle_, state_;
    juce::TextButton neuralCore_{"NEXUS CORE"};
    juce::TextEditor instruction_;
    juce::TextButton execute_{"ANALYSER"};
    juce::OwnedArray<juce::Label> agents_;
};
