#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Presets.h"

class AshgraveMixProcessor : public juce::AudioProcessor
{
public:
    AshgraveMixProcessor();

    void prepareToPlay (double sampleRate, int) override   { engine.prepare (sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return true; }
    const juce::String getName() const override             { return "AshgraveMix"; }
    bool acceptsMidi() const override                       { return false; }
    bool producesMidi() const override                      { return false; }
    double getTailLengthSeconds() const override            { return 0.0; }
    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // presets (call from the window only)
    void applyFactoryPreset (int index);
    juce::StringArray userPresetNames() const;
    bool saveUserPreset (const juce::String& name);
    void loadUserPreset (const juce::String& name);
    static juce::File presetFolder();

    juce::AudioProcessorValueTreeState apvts;
    ashgrave::Engine engine;
    std::atomic<bool> learning { false };
    juce::String presetName, presetGroup;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::unique_ptr<juce::XmlElement> createStateXml();
    void applyStateXml (const juce::XmlElement&);
    void setParam (const juce::String& id, float value);

    std::atomic<float>* match = nullptr;
    std::array<std::atomic<float>*, ashgrave::kBands> trim {};
    std::atomic<float> *thr = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr,
                       *drive = nullptr, *satMix = nullptr, *width = nullptr, *ceiling = nullptr, *bypass = nullptr;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AshgraveMixProcessor)
};
