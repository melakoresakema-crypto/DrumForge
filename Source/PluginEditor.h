#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

struct ForgeLook : juce::LookAndFeel_V4
{
    ForgeLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

class DrumForgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DrumForgeEditor (DrumForgeProcessor&);
    ~DrumForgeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh() { timerCallback(); }

private:
    void timerCallback() override;
    void drawCurve (juce::Graphics&, juce::Rectangle<float>);
    juce::StringArray describe (const Profile&, const df::EqDesign&) const;

    static constexpr int kKnobs = 11;
    DrumForgeProcessor& processor;
    ForgeLook look;
    juce::ComboBox style;
    juce::TextButton learn, reference;
    juce::ToggleButton compare { "Compare with original (level matched)" };
    std::array<juce::Slider, kKnobs> knobs;
    std::array<juce::Label, kKnobs> labels;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compareAttachment;
};
