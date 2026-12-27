#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "nexus/ModelManager.h"
#include "nexus/LocalInference.h"
#include "nexus/AudioGeneration.h"
#include "nexus/MultimodalIntelligence.h"
#include "nexus/MultimodalMemory.h"
#include "nexus/MultimodalLearning.h"
#include "nexus/MultimodalPersonalization.h"
#include <thread>
#include <atomic>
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
    void run(bool generate=false,bool audio=false);
    void exportMidi();
    void exportAudio();
    void exportStems();
    void understandAudio();
    void separateAudio();
    juce::ComboBox language_, agents_, models_, responseStyle_, focus_, experience_;
    juce::Label title_, subtitle_, state_, details_, midiDetails_, audioDetails_, learningDetails_;
    juce::TextButton import_, assign_, remove_, execute_, cancel_, midiImport_, midiClear_, generate_, midiExport_, audioGenerate_, audioExport_, stemsExport_, audioUnderstand_, sourceSeparate_, audioClear_, memoryClear_, useful_, revise_, learningReset_, profileSave_, profileLoad_;
    juce::TextEditor instruction_, output_;
    nexus::PersonalProfile profile() const;
    void profileChanged();
    void saveProfile();
    void loadProfile();
    nexus::MultimodalMemory memory_;
    nexus::MultimodalLearning learning_;
    nexus::LearningScope learningScope() const;
    std::optional<nexus::ResponseStyle> selectedStyle() const;
    std::optional<nexus::MusicalContext> musicalContext_;
    juce::String midiName_, audioName_;
    std::shared_ptr<const nexus::AudioUnderstanding> audioContext_;
    std::shared_ptr<const std::vector<std::uint8_t>> generatedMidi_, generatedAudio_;
    std::shared_ptr<const nexus::GeneratedMultitrack> generatedStems_;
    nexus::ModelManager manager_;
    std::vector<nexus::ModelInfo> entries_;
    std::unique_ptr<juce::FileChooser> chooser_;
    std::thread worker_;
    std::shared_ptr<std::atomic_bool> cancelled_;
    bool busy_=false;
};

