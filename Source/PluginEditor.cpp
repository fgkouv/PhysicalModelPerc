#include "PluginEditor.h"

PhysicalModelAudioProcessorEditor::PhysicalModelAudioProcessorEditor(PhysicalModelAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processorRef(p),
      stiffnessAttachment(p.apvts, "stiffness", stiffnessSlider),
      dampingAttachment(p.apvts, "damping", dampingSlider),
      thicknessAttachment(p.apvts, "thickness", thicknessSlider),
      volumeAttachment(p.apvts, "volume", volumeSlider),
      materialAttachment(p.apvts, "material", materialBox)
{
    textFont = juce::Font(juce::Typeface::createSystemTypefaceFor (BinaryData::SHPinscherRegular_otf, BinaryData::SHPinscherRegular_otfSize));
    customLookAndFeel = std::make_unique<CustomLookAndFeel>(textFont);
    
    auto setupSlider = [this](juce::Slider& s, juce::Label& l, const juce::String& text)
    {
        s.setLookAndFeel(customLookAndFeel.get());
        s.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible(s);

        l.setFont(labelFontSize);
        l.setFont(textFont);
        l.setColour(juce::Label::ColourIds::textColourId, juce::Colours::black);
        l.setJustificationType(juce::Justification::centred);
        l.setText(text, juce::dontSendNotification);
        addAndMakeVisible(l);
    };

    setupSlider(stiffnessSlider, stiffnessLabel, "Stiffness");
    setupSlider(dampingSlider, dampingLabel, "Damping");
    setupSlider(thicknessSlider, thicknessLabel, "Thickness");
    setupSlider(volumeSlider, volumeLabel, "Volume");
    
    volumeSlider.setPopupDisplayEnabled(true, false, this);

    materialBox.setTextWhenNothingSelected ("Select a texture option");
    materialBox.setLookAndFeel(customLookAndFeel.get());
    materialBox.addItemList({ "Bright metallic", "Dark woody" }, 1);
    addAndMakeVisible(materialBox);

    materialLabel.setText("Material", juce::dontSendNotification);
    materialLabel.attachToComponent(&materialBox, true);
    materialLabel.setFont(textFont);
    addAndMakeVisible(materialLabel);

    setSize (400, 400);
    
}

void PhysicalModelAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    
    float width = getWidth();
    float height = getHeight();
    
    juce::Rectangle<int> logoArea = juce::Rectangle<int>(0.6 * width, 0.75 * height, 0.3f * width, 0.2f * height);
    juce::Font logoFont = juce::FontOptions(juce::Typeface::createSystemTypefaceFor (BinaryData::Lombok_otf, BinaryData::Lombok_otfSize));
    
    g.setFont(logoFont);
    g.setFont(28.f);
    g.drawFittedText("QUA.REJ", logoArea, juce::Justification::centredBottom, 1);
    
    g.setFont(logoFont);
    g.setFont(24.f);
    g.drawFittedText("PHYSICAL MODEL PERCUSSION", titleArea, juce::Justification::centred, 1);
}

void PhysicalModelAudioProcessorEditor::resized()
{
    float width = getWidth();
    
    titleArea = juce::Rectangle<int>(5, 5, width - 20, 30);
    
    float horizontalOffset = 10.f;
    float labelHeight = labelFontSize + 3.f;

    float knobSize = 0.33f * (width - 2 * horizontalOffset);
    float topRowElementsWidth = 0.5f * (width - 2 * horizontalOffset);
    float xPos = 10.f;
    float yPos = titleArea.getBottom() + 10;
    
    xPos += 2 * knobSize;
    volumeLabel.setBounds(xPos, yPos, knobSize, labelHeight);
    yPos += labelHeight;
    volumeSlider.setBounds(xPos, yPos, knobSize, knobSize);
    
    xPos = 10.f;
    materialBox.setBounds(xPos, yPos + 0.33f * (labelHeight + knobSize), topRowElementsWidth, 0.5 * knobSize);
    
    xPos = 10.f;
    yPos = volumeSlider.getBottom() + 10.f;
    stiffnessLabel.setBounds(xPos, yPos, knobSize, labelHeight);
    yPos += labelHeight;
    stiffnessSlider.setBounds(xPos, yPos, knobSize, knobSize);
    
    xPos += knobSize;
    yPos -= labelHeight;
    dampingLabel.setBounds(xPos, yPos, knobSize, labelHeight);
    yPos += labelHeight;
    dampingSlider.setBounds(xPos, yPos, knobSize, knobSize);
    
    xPos += knobSize;
    yPos -= labelHeight;
    thicknessLabel.setBounds(xPos, yPos, knobSize, labelHeight);
    yPos += labelHeight;
    thicknessSlider.setBounds(xPos, yPos, knobSize, knobSize);
}
