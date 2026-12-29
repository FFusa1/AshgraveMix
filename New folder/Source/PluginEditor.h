#pragma once
#include "PluginProcessor.h"

// A knob that draws itself with its name and value underneath.
class KnobSlider : public juce::Slider
{
public:
    explicit KnobSlider (const juce::String& labelText);
    void paint (juce::Graphics&) override;
private:
    juce::String label;
};

// One tone band: shows the gain being applied; drag up or down to trim it.
class BandSlider : public juce::Slider
{
public:
    BandSlider();
    void paint (juce::Graphics&) override;
    juce::String name, freq;
    std::function<float()> appliedDb;
};

class AshgraveMixEditor : public juce::AudioProcessorEditor,
                          private juce::Timer,
                          private juce::ListBoxModel
{
public:
    explicit AshgraveMixEditor (AshgraveMixProcessor&);
    ~AshgraveMixEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Row { bool header; juce::String text; int factoryIndex; };

    void timerCallback() override;
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void rebuildRows();
    void stepPreset (int delta);
    void selectRow (int row);
    void askForPresetName();
    void drawGraph (juce::Graphics&, juce::Rectangle<float>);
    void styleButton (juce::TextButton&);

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    AshgraveMixProcessor& proc;
    std::vector<Row> rows;
    juce::ListBox presetList;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, bypassButton { "BYPASS" },
                     saveButton { "+ Save current as preset" }, learnButton { "LEARN FROM SONG" };
    juce::Slider matchSlider;
    std::array<BandSlider, ashgrave::kBands> bands;
    KnobSlider thr { "THRESHOLD" }, ratio { "RATIO" }, attack { "ATTACK" }, release { "RELEASE" },
               drive { "DRIVE" }, satMix { "MIX" }, width { "STEREO" }, ceiling { "CEILING" };
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<ButtonAttachment> bypassAttachment;
    int seenLearnCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AshgraveMixEditor)
};
