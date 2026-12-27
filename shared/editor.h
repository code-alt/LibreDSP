// The window: name and presets on top, the plugin's own picture in the middle,
// one row of controls, and a line that explains whatever the mouse is over.
#pragma once

#include "plugin.h"

namespace ldsp
{
juce::Font serif (float height);
juce::Font sans (float height);

class Look : public juce::LookAndFeel_V4
{
public:
    explicit Look (Theme);
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;

private:
    Theme theme;
};

// A slim bar you drag sideways, for settings that live inside a canvas.
class Bar : public juce::Component
{
public:
    Bar (Plugin&, const juce::String& paramId);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    Plugin& plugin;
    juce::RangedAudioParameter* target;
    float grabbed = 0;
};

class Editor : public juce::AudioProcessorEditor,
               private juce::Timer
{
public:
    explicit Editor (Plugin&);
    ~Editor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

private:
    struct Control;
    struct Arrow;
    struct Content;
    void timerCallback() override;
    void step (int by);

    Plugin& plugin;
    Look look;
    int baseHeight = 0, idleFrames = 0;
    std::unique_ptr<Content> content;
    std::unique_ptr<Canvas> canvas;
    std::vector<std::unique_ptr<Control>> controls;
    juce::ComboBox presets;
    std::unique_ptr<Arrow> previous, next;
    juce::TextButton dice, undo;
};
} // namespace ldsp
