#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Skin.h"

//==============================================================================
class PutneyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PutneyLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
    juce::Font getSliderPopupFont (juce::Slider&) override { return Skin::heavyFont (12.0f); }
    juce::Font getPopupMenuFont() override { return Skin::heavyFont (13.0f); }

private:
    std::map<int, juce::Image> knobCache;
};

//==============================================================================
// A selector knob with a backlit window. Drag to change, or click the window for a menu.
class SelectorSlider : public juce::Slider
{
public:
    SelectorSlider();
    void mouseDown (const juce::MouseEvent&) override;
};

// An LCD number with - and + keys: drag the digits, scroll, or tap the keys.
class NumberBox : public juce::Component
{
public:
    explicit NumberBox (juce::RangedAudioParameter& param);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void step (int delta);
    int value() const;
    void setValue (int v);
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::TextButton minus, plus;
    juce::Rectangle<float> lcd;
    int dragStart = 0;
};

//==============================================================================
// The patch matrix: click a hole to pin it, click a pin to change its colour, right-click to pull it out.
class MatrixPanel : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MatrixPanel (PutneyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();

private:
    bool holeAt (juce::Point<float> local, int& src, int& dst) const;
    PutneyProcessor& processor;
    Skin::MatrixView view;
};

// The joystick: drag the ball; double-click to centre it. The mod wheel pushes Y as well.
class JoystickPanel : public juce::Component
{
public:
    explicit JoystickPanel (PutneyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void refresh();

private:
    void moveTo (juce::Point<float> local);
    PutneyProcessor& processor;
    juce::RangedAudioParameter* px;
    juce::RangedAudioParameter* py;
    float x = 0.0f, y = 0.0f;
    bool held = false;
};

class ScopePanel : public juce::Component
{
public:
    explicit ScopePanel (PutneyProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void capture();

private:
    PutneyProcessor& processor;
    float shown[600] {};
    bool live = false;
};

// The sequencer's sixteen on/off keys and their lamps
class StepKeys : public juce::Component
{
public:
    explicit StepKeys (PutneyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    void refresh();

private:
    int keyAt (juce::Point<float> local) const;
    PutneyProcessor& processor;
    int playing = -1, steps = 8, hover = -1;
    bool on[16] {};
};

class TriggerButton : public juce::Component
{
public:
    explicit TriggerButton (PutneyProcessor& p) : processor (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }

private:
    PutneyProcessor& processor;
    bool down = false;
};

class HitArea : public juce::Component
{
public:
    std::function<void()> onClick;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

//==============================================================================
// The 1120 x 1460 front panel; the editor scales it to the window.
class FrontPanel : public juce::Component
{
public:
    explicit FrontPanel (PutneyProcessor&);
    ~FrontPanel() override;
    void paint (juce::Graphics&) override;
    void tick();

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    void showPatchMenu();
    juce::String patchName() const;

    PutneyProcessor& processor;
    PutneyLookAndFeel lnf;
    std::vector<std::unique_ptr<juce::Component>> widgets;
    std::vector<std::unique_ptr<APVTS::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<APVTS::ButtonAttachment>> buttonAttachments;
    MatrixPanel matrix;
    JoystickPanel joystick;
    ScopePanel scope;
    StepKeys stepKeys;
    TriggerButton trigger;
    HitArea patchArea;
    juce::TooltipWindow tooltips { this, 400 };

    juce::Image background;
    float backgroundScale = 0.0f;
    int lastBoardVersion = -1, lastPatchVersion = -1, boardVersionAtLoad = -1, frame = 0;
    bool envLampOn = false;
};

//==============================================================================
class PutneyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PutneyEditor (PutneyProcessor&);
    ~PutneyEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

private:
    void timerCallback() override { panel.tick(); }
    FrontPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PutneyEditor)
};
