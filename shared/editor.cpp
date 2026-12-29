#include "editor.h"

#include <BinaryData.h>

namespace ldsp
{
constexpr int kWidth = 900, kHeader = 64, kControls = 128, kFooter = 30;

static juce::Typeface::Ptr serifFace()
{
    static auto f = juce::Typeface::createSystemTypefaceFor (BinaryData::YoungSerifRegular_ttf, BinaryData::YoungSerifRegular_ttfSize);
    return f;
}

static juce::Typeface::Ptr sansFace()
{
    static auto f = juce::Typeface::createSystemTypefaceFor (BinaryData::IBMPlexSansCondensedMedium_ttf, BinaryData::IBMPlexSansCondensedMedium_ttfSize);
    return f;
}

juce::Font serif (float height) { return juce::Font (juce::FontOptions (serifFace()).withHeight (height)); }
juce::Font sans (float height)  { return juce::Font (juce::FontOptions (sansFace()).withHeight (height)); }

//==============================================================================
Look::Look (Theme t) : theme (t)
{
    setDefaultSansSerifTypeface (sansFace());
    const auto clear = juce::Colours::transparentBlack;
    setColour (juce::Slider::textBoxTextColourId, t.ink.withAlpha (0.75f));
    setColour (juce::Slider::textBoxOutlineColourId, clear);
    setColour (juce::Slider::textBoxBackgroundColourId, clear);
    setColour (juce::Slider::textBoxHighlightColourId, t.accent.withAlpha (0.4f));
    setColour (juce::Label::textColourId, t.ink);
    setColour (juce::Label::textWhenEditingColourId, t.ink);
    setColour (juce::Label::outlineWhenEditingColourId, t.ink.withAlpha (0.4f));
    setColour (juce::TextEditor::textColourId, t.ink);
    setColour (juce::TextEditor::highlightedTextColourId, t.ink);
    setColour (juce::TextEditor::highlightColourId, t.accent.withAlpha (0.4f));
    setColour (juce::TextEditor::focusedOutlineColourId, clear);
    setColour (juce::CaretComponent::caretColourId, t.ink);
    setColour (juce::ComboBox::textColourId, t.ink);
    setColour (juce::ComboBox::arrowColourId, t.ink);
    setColour (juce::TextButton::textColourOffId, t.ink);
    setColour (juce::TextButton::textColourOnId, t.ground);
    setColour (juce::PopupMenu::backgroundColourId, t.ground.interpolatedWith (t.ink, 0.08f));
    setColour (juce::PopupMenu::textColourId, t.ink);
    setColour (juce::PopupMenu::headerTextColourId, t.ink.withAlpha (0.65f));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.ink);
    setColour (juce::PopupMenu::highlightedTextColourId, t.ground);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float r = std::min (area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);
    const bool lit = s.isMouseOverOrDragging() || s.hasKeyboardFocus (true);

    g.setColour (theme.ink.withAlpha (lit ? 0.20f : 0.12f));
    g.fillEllipse (juce::Rectangle<float> (2 * r - 10, 2 * r - 10).withCentre (c));

    // Controls that go negative fill from the middle.
    const float from = s.getMinimum() < 0 ? start + (float) s.valueToProportionOfLength (0) * (end - start) : start;
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, r, r, 0, start, end, true);
    value.addCentredArc (c.x, c.y, r, r, 0, from, angle, true);
    g.setColour (theme.ink.withAlpha (0.25f));
    g.strokePath (track, juce::PathStrokeType (1.5f));
    g.setColour (theme.accent);
    g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    g.setColour (theme.ink);
    const juce::Line<float> pointer (c.getPointOnCircumference (r * 0.30f, angle), c.getPointOnCircumference (r - 6.0f, angle));
    g.drawLine (pointer, 2.5f);
}

juce::Label* Look::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (sans (14.0f));
    l->setJustificationType (juce::Justification::centred);
    return l;
}

void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto area = juce::Rectangle<int> (w, h).toFloat();
    g.setColour (theme.ink.withAlpha (box.isMouseOver (true) || box.hasKeyboardFocus (true) ? 0.20f : 0.12f));
    g.fillRoundedRectangle (area, 3.0f);
    juce::Path p;
    const float cx = (float) w - 12.0f, cy = (float) h * 0.5f;
    p.startNewSubPath (cx - 3.5f, cy - 1.5f);
    p.lineTo (cx, cy + 2.0f);
    p.lineTo (cx + 3.5f, cy - 1.5f);
    g.setColour (theme.ink);
    g.strokePath (p, juce::PathStrokeType (1.5f));
}

juce::Font Look::getComboBoxFont (juce::ComboBox&)               { return sans (15.0f); }
juce::Font Look::getPopupMenuFont()                              { return sans (16.0f); }
juce::Font Look::getTextButtonFont (juce::TextButton&, int)      { return sans (15.0f); }

void Look::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    g.setFont (sans (14.0f));
    g.setColour (findColour (juce::PopupMenu::headerTextColourId));
    g.drawText (name, area.withTrimmedLeft (12).withTrimmedBottom (3), juce::Justification::bottomLeft);
}

// Long preset lists get a second column instead of running off the screen.
juce::PopupMenu::Options Look::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label&)
{
    return juce::PopupMenu::Options().withTargetComponent (&box).withInitiallySelectedItem (box.getSelectedId())
        .withMinimumWidth (box.getWidth()).withMaximumNumColumns (2).withStandardItemHeight (23);
}

void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (2, 0, box.getWidth() - 20, box.getHeight());
    l.setFont (getComboBoxFont (box));
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const bool on = b.getToggleState();
    g.setColour (on ? theme.accent : theme.ink.withAlpha (down ? 0.30f : (over || b.hasKeyboardFocus (true)) ? 0.20f : 0.12f));
    g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 3.0f);
}

//==============================================================================
Bar::Bar (Plugin& p, const juce::String& id) : plugin (p), target (p.param (id))
{
    for (auto& spec : p.info.params)
        if (spec.id == id)
            getProperties().set ("hint", spec.hint);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void Bar::paint (juce::Graphics& g)
{
    const auto& t = plugin.info.theme;
    auto area = getLocalBounds().toFloat();
    g.setColour (t.ink.withAlpha (isMouseOverOrDragging() ? 0.20f : 0.12f));
    g.fillRoundedRectangle (area, 3.0f);
    g.setColour (t.ink.withAlpha (0.45f));
    g.fillRect (area.removeFromBottom (2.0f).withWidth (area.getWidth() * target->getValue()));
    g.setColour (t.ink);
    g.setFont (sans (15.0f));
    const auto text = getLocalBounds().reduced (8, 0);
    g.drawText (target->getName (32).fromLastOccurrenceOf (" ", false, false), text, juce::Justification::centredLeft);
    g.drawText (target->getCurrentValueAsText(), text, juce::Justification::centredRight);
}

void Bar::mouseDown (const juce::MouseEvent&)        { grabbed = target->getValue(); target->beginChangeGesture(); }
void Bar::mouseUp (const juce::MouseEvent&)          { target->endChangeGesture(); }
void Bar::mouseDoubleClick (const juce::MouseEvent&) { target->setValueNotifyingHost (target->getDefaultValue()); }
void Bar::mouseDrag (const juce::MouseEvent& e)
{
    target->setValueNotifyingHost (clamp01 (grabbed + (float) e.getDistanceFromDragStartX() / (float) std::max (120, getWidth())));
}

//==============================================================================
struct Editor::Control : juce::Component
{
    Control (Plugin& p, const Param& spec)
    {
        getProperties().set ("hint", spec.hint);
        name.setText (spec.name, juce::dontSendNotification);
        name.setFont (sans (15.0f));
        name.setJustificationType (juce::Justification::centred);
        name.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (name);

        if (spec.toggle)
        {
            button.setButtonText ("Off");
            button.setClickingTogglesState (true);
            button.setTitle (spec.name);
            button.onStateChange = [this] { button.setButtonText (button.getToggleState() ? "On" : "Off"); };
            addAndMakeVisible (button);
            buttonLink = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.state, spec.id, button);
        }
        else if (! spec.choices.isEmpty())
        {
            box.addItemList (spec.choices, 1);
            box.setTitle (spec.name);
            box.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (box);
            boxLink = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, spec.id, box);
        }
        else
        {
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 20);
            slider.setTitle (spec.name);
            slider.setMouseDragSensitivity (220);
            addAndMakeVisible (slider);
            sliderLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.state, spec.id, slider);
            slider.setDoubleClickReturnValue (true, spec.def);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();
        name.setBounds (area.removeFromTop (22));
        slider.setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), 80), area.getHeight()));
        box.setBounds (area.withSizeKeepingCentre (area.getWidth() - 6, 26).translated (0, -10));
        button.setBounds (area.withSizeKeepingCentre (54, 26).translated (0, -10));
    }

    juce::Label name;
    juce::Slider slider;
    juce::ComboBox box;
    juce::TextButton button;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> boxLink;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonLink;
};

struct Editor::Arrow : juce::Button
{
    Arrow (const juce::String& title, bool left) : juce::Button (title), pointsLeft (left) {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float d = pointsLeft ? 3.5f : -3.5f;
        juce::Path p;
        p.startNewSubPath (c.x + d, c.y - 6);
        p.lineTo (c.x - d, c.y);
        p.lineTo (c.x + d, c.y + 6);
        g.setColour (findColour (juce::ComboBox::textColourId).withAlpha (over ? 1.0f : 0.7f));
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
    bool pointsLeft;
};

struct Editor::Content : juce::Component
{
    explicit Content (Plugin& p) : plugin (p) {}
    void paint (juce::Graphics& g) override
    {
        const auto& t = plugin.info.theme;
        g.fillAll (t.ground);
        g.setColour (t.ink);
        g.setFont (serif (34.0f));
        g.drawText (plugin.info.name, 22, 0, 240, kHeader, juce::Justification::centredLeft);

        auto footer = getLocalBounds().removeFromBottom (kFooter).reduced (22, 0).translated (0, -4);
        g.setFont (sans (15.0f));
        g.setColour (t.ink.withAlpha (0.75f));
        g.drawText (status, footer.removeFromRight (150), juce::Justification::centredRight);
        g.drawText (hint, footer, juce::Justification::centredLeft);
    }
    Plugin& plugin;
    juce::String hint, status;
};

//==============================================================================
Editor::Editor (Plugin& p) : AudioProcessorEditor (p), plugin (p), look (p.info.theme)
{
    setLookAndFeel (&look);
    baseHeight = kHeader + p.info.canvasHeight + kControls + kFooter;
    content = std::make_unique<Content> (p);
    content->setBounds (0, 0, kWidth, baseHeight);
    addAndMakeVisible (*content);

    canvas = p.createCanvas();
    content->addAndMakeVisible (*canvas);
    canvas->setBounds (0, kHeader, kWidth, p.info.canvasHeight);

    std::vector<Control*> row;
    for (auto& spec : p.info.params)
        if (spec.onPanel)
        {
            controls.push_back (std::make_unique<Control> (p, spec));
            content->addAndMakeVisible (*controls.back());
        }
    const int cell = (kWidth - 24) / (int) controls.size();
    int x = (kWidth - cell * (int) controls.size()) / 2;
    for (auto& c : controls)
    {
        c->setBounds (x, kHeader + p.info.canvasHeight + 10, cell, kControls - 14);
        x += cell;
    }

    int listed = 0;   // a long list gets a second column, starting at a heading
    for (juce::String group : { "Everyday", "Styles", "Stutter", "Drums", "Bass", "Vocals", "Instruments", "Strange" })
    {
        if (std::none_of (p.info.presets.begin(), p.info.presets.end(), [&] (auto& preset) { return preset.group == group; })) continue;
        if (listed > 0 && p.info.presets.size() > 40 && 2 * listed >= (int) p.info.presets.size())
        {
            presets.getRootMenu()->addColumnBreak();
            listed = -1000;
        }
        presets.addSectionHeading (group);
        for (int i = 0; i < (int) p.info.presets.size(); ++i)
            if (p.info.presets[(size_t) i].group == group)
            {
                presets.addItem (p.info.presets[(size_t) i].name, i + 1);
                ++listed;
            }
    }
    presets.setSelectedId (p.presetIndex + 1, juce::dontSendNotification);
    presets.setTitle ("Preset");
    presets.onChange = [this] { plugin.applyPreset (presets.getSelectedId() - 1); };
    content->addAndMakeVisible (presets);
    presets.setBounds (300, 18, 250, 28);

    previous = std::make_unique<Arrow> ("Previous preset", true);
    next = std::make_unique<Arrow> ("Next preset", false);
    previous->setBounds (268, 18, 28, 28);
    next->setBounds (554, 18, 28, 28);
    previous->onClick = [this] { step (-1); };
    next->onClick = [this] { step (1); };
    content->addAndMakeVisible (*previous);
    content->addAndMakeVisible (*next);

    dice.setButtonText ("Dice");
    dice.setBounds (kWidth - 22 - 64 - 8 - 64, 18, 64, 28);
    dice.getProperties().set ("hint", "Random settings. Mix and Output stay where they are.");
    dice.onClick = [this] { plugin.dice(); };
    undo.setButtonText ("Undo");
    undo.setBounds (kWidth - 22 - 64, 18, 64, 28);
    undo.getProperties().set ("hint", "Go back to before the last preset or dice roll.");
    undo.onClick = [this] { plugin.undo(); };
    content->addAndMakeVisible (dice);
    content->addAndMakeVisible (undo);

    const double scale = std::clamp ((double) p.state.state.getProperty ("scale", 1.0), 0.67, 2.0);
    sendLookAndFeelChange();   // sliders built their value boxes before they knew about the theme
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) kWidth / baseHeight);
    setResizeLimits (kWidth * 2 / 3, baseHeight * 2 / 3, kWidth * 2, baseHeight * 2);
    setSize (juce::roundToInt (kWidth * scale), juce::roundToInt (baseHeight * scale));
    startTimerHz (30);
}

Editor::~Editor() { setLookAndFeel (nullptr); }

void Editor::step (int by)
{
    const int count = presets.getNumItems();
    plugin.applyPreset (presets.getItemId ((presets.indexOfItemId (plugin.presetIndex + 1) + by + count) % count) - 1);
    presets.setSelectedId (plugin.presetIndex + 1, juce::dontSendNotification);
}

void Editor::resized()
{
    const float scale = (float) getWidth() / (float) kWidth;
    content->setTransform (juce::AffineTransform::scale (scale));
    plugin.state.state.setProperty ("scale", scale, nullptr);
}

void Editor::timerCallback()
{
    if (! isShowing())
        return;

    // Nothing is moving while the plugin sleeps, so the picture can slow right down too.
    if (! plugin.isAsleep() || ++idleFrames % 6 == 0)
        canvas->tick();

    juce::String hint;
    for (auto* c = getComponentAt (getMouseXYRelative()); c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("hint"))
        {
            hint = c->getProperties()["hint"].toString();
            break;
        }

    juce::String status;
    if (plugin.isAsleep())
        status = "Idle";
    else if (plugin.getLatencySamples() > 0 && plugin.getSampleRate() > 0)
        status = juce::String (juce::roundToInt (1000.0 * plugin.getLatencySamples() / plugin.getSampleRate())) + " ms latency";

    undo.setEnabled (plugin.canUndo());
    undo.setAlpha (plugin.canUndo() ? 1.0f : 0.4f);
    if (hint != content->hint || status != content->status)
    {
        content->hint = hint;
        content->status = status;
        content->repaint (0, baseHeight - kFooter - 4, kWidth, kFooter + 4);
    }
}

juce::AudioProcessorEditor* Plugin::createEditor() { return new Editor (*this); }
} // namespace ldsp
