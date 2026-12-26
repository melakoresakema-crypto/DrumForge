#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"

struct Profile { df::Analysis drums, reference; };

class DrumForgeProcessor : public juce::AudioProcessor
{
public:
    DrumForgeProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }
    const juce::String getName() const override         { return "DrumForge"; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 2.0; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void applyStyle (int index);        // message thread
    void clearReference();
    Profile getProfile() const;
    df::Settings getSettings() const;

    juce::AudioProcessorValueTreeState apvts;
    df::Engine engine;
    std::atomic<int> learnRequest { 0 }; // 1 drums, 2 reference, 3 stop

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    mutable juce::SpinLock lock;
    Profile shared;                      // guarded by lock
    std::atomic<bool> sharedDirty { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumForgeProcessor)
};
