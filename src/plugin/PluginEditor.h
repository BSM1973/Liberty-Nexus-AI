#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "nexus/ModelManager.h"
#include "nexus/LocalInference.h"
#include <thread>
class NexusEditor final : public juce::AudioProcessorEditor {
public:
    explicit NexusEditor(NexusProcessor&);
    ~NexusEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void refresh();
    void translate();
    void persist();
    void restore();
    void run();
    juce::ComboBox language_, agents_, models_;
    juce::Label title_, subtitle_, state_, details_;
    juce::TextButton import_, assign_, remove_, execute_;
    juce::TextEditor instruction_, output_;
    nexus::ModelManager manager_;
    std::vector<nexus::ModelInfo> entries_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::jthread worker_;
    bool busy_=false;
};
