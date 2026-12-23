#pragma once

#include "PluginProcessor.h"
#include "BinaryData.h"

class PhysicalModelAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PhysicalModelAudioProcessorEditor(PhysicalModelAudioProcessor&);
    ~PhysicalModelAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class CustomLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        CustomLookAndFeel(juce::Font customFont)
        {
            customTypeface = customFont.getTypefacePtr();
        }
        
        juce::Font getComboBoxFont (juce::ComboBox& box) override
        {
            return getCustomFont (14.0f);
        }

        juce::Font getPopupMenuFont() override
        {
            return getCustomFont (14.0f);
        }

    private:
        juce::Typeface::Ptr customTypeface;
        juce::Font getCustomFont (float height)
        {
            return juce::Font (juce::FontOptions (customTypeface).withHeight (height));
        }
    };
    
    std::unique_ptr<CustomLookAndFeel> customLookAndFeel;
    
    PhysicalModelAudioProcessor& processorRef;

    juce::Slider stiffnessSlider, dampingSlider, thicknessSlider, volumeSlider;
    juce::Label stiffnessLabel, dampingLabel, thicknessLabel, volumeLabel;
    juce::ComboBox materialBox;
    juce::Label materialLabel;
    
    juce::Rectangle<int> titleArea;
    const int labelFontSize { 20 } ;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    SliderAttachment stiffnessAttachment;
    SliderAttachment dampingAttachment;
    SliderAttachment thicknessAttachment;
    SliderAttachment volumeAttachment;
    ComboBoxAttachment materialAttachment;
    
    juce::Font textFont;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PhysicalModelAudioProcessorEditor)
};
