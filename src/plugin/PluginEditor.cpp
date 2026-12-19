#include "PluginEditor.h"
#include "nexus/AgentRegistry.h"
NexusEditor::NexusEditor(NexusProcessor& processor) : juce::AudioProcessorEditor(processor) {
    setSize(1100, 710);
    setResizable(true, true);
    setResizeLimits(720, 540, 2000, 1300);
    title_.setText("LIBERTY  NEXUS  AI", juce::dontSendNotification);
    title_.setFont(juce::Font(juce::FontOptions(30.f, juce::Font::bold)));
    title_.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(title_);
    subtitle_.setText("UNIVERSAL NEURAL INTELLIGENCE  /  v0.1.1", juce::dontSendNotification);
    subtitle_.setColour(juce::Label::textColourId, juce::Colour(0xff6bcfff));
    addAndMakeVisible(subtitle_);
    language_.addItem("Français", 1); language_.addItem("English", 2);
    language_.setSelectedId(1); addAndMakeVisible(language_);
    neuralCore_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xff13314c));
    neuralCore_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff8be8ff));
    neuralCore_.setEnabled(false); addAndMakeVisible(neuralCore_);
    instruction_.setMultiLine(true);
    instruction_.setTextToShowWhenEmpty("Décris ton objectif musical…", juce::Colour(0xff7188a4));
    addAndMakeVisible(instruction_);
    execute_.onClick = [this] {
        state_.setText(language_.getSelectedId() == 1
            ? "Aucun modèle IA connecté. Exécution indisponible en v0.1."
            : "No AI model connected. Execution unavailable in v0.1.", juce::dontSendNotification);
    };
    addAndMakeVisible(execute_);
    state_.setColour(juce::Label::textColourId, juce::Colour(0xffddbc7b));
    state_.setText("Architecture initiale — IA non connectées", juce::dontSendNotification);
    addAndMakeVisible(state_);
    for (const auto& a : nexus::AgentRegistry::all()) {
        auto* label = new juce::Label();
        label->setText(juce::String::fromUTF8(a.displayName.data(), static_cast<int>(a.displayName.size())) + "  ·  OFFLINE", juce::dontSendNotification);
        label->setColour(juce::Label::textColourId, juce::Colour(0xff94b9d1));
        label->setFont(juce::Font(juce::FontOptions(13.f)));
        addAndMakeVisible(label); agents_.add(label);
    }
}
void NexusEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff090f1c));
    auto bounds = getLocalBounds().toFloat();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff15263e), bounds.getCentreX(), 0.f,
                                           juce::Colour(0xff080c16), bounds.getCentreX(), bounds.getBottom(), false));
    g.fillRoundedRectangle(bounds.reduced(8.f), 15.f);
    auto cx = (float)getWidth()*0.5f, cy = (float)getHeight()*0.37f;
    for (int r : {75, 110, 150}) {
        g.setColour(juce::Colour(0xff2476a2).withAlpha(0.35f));
        g.drawEllipse(cx-r, cy-r, (float)r*2, (float)r*2, 1.f);
    }
    g.setColour(juce::Colour(0xff38cfff).withAlpha(0.18f));
    g.fillEllipse(cx-69, cy-69, 138.f, 138.f);
    g.setColour(juce::Colour(0xff72dbff));
    g.drawEllipse(cx-69, cy-69, 138.f, 138.f, 2.f);
}
void NexusEditor::resized() {
    auto area = getLocalBounds().reduced(22);
    title_.setBounds(area.removeFromTop(46).removeFromLeft(480));
    subtitle_.setBounds(24, 64, getWidth()-260, 24);
    language_.setBounds(getWidth()-164, 23, 140, 30);
    neuralCore_.setBounds(getWidth()/2-85, (int)(getHeight()*0.37)-22, 170, 44);
    const int gap = 8, sideW = juce::jlimit(170, 255, getWidth()/4);
    int h = juce::jmax(22, (getHeight()-146 - (int)((agents_.size()-1)*gap))/agents_.size());
    int y = 116;
    for (int i=0; i<agents_.size(); ++i) {
        bool left = i < 8;
        int row = left ? i : i-8;
        agents_[i]->setBounds(left ? 26 : getWidth()-sideW-26, y + row*(h+gap), sideW, h);
    }
    instruction_.setBounds(getWidth()/2-juce::jmin(300, getWidth()/3), getHeight()-139,
                            juce::jmin(600, (getWidth()*2)/3), 62);
    execute_.setBounds(getWidth()/2-85, getHeight()-65, 170, 31);
    state_.setBounds(24, getHeight()-34, getWidth()/2-112, 23);
}
