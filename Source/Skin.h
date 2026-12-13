#pragma once
#include <juce_graphics/juce_graphics.h>
#include "Parameters.h"
#include "Matrix.h"

// Everything visual, in a fixed 1120 x 1460 design space (portrait: the hands-on parts on top, the knobs below). The BdV house style:
// walnut cheeks, brass nameplate, a panel of aged cream aluminium, Moog-style knobs, nickel switches,
// and the VCS3-style pin board on aged printed aluminium.
namespace Skin
{
constexpr float W = 1120.0f, H = 1460.0f;

namespace Col
{
    const juce::Colour face       { 0xff1f1d1a };
    const juce::Colour legend     { 0xffeae0c8 };
    const juce::Colour legendDim  { 0xffa89c84 };
    const juce::Colour amber      { 0xfff2a93b };
    const juce::Colour lampRed    { 0xffff4a26 };
    const juce::Colour lampAmber  { 0xffffb22e };
    const juce::Colour lampGreen  { 0xff8cff6a };
    const juce::Colour silverHi   { 0xffe4e0d6 };
    const juce::Colour silverLo   { 0xff8f8a80 };
    const juce::Colour ink        { 0xff25221e };   // screen print on the cream panel
    const juce::Colour inkDim     { 0xff5e564a };
}

void setTypefaces (juce::Typeface::Ptr logoItalic, juce::Typeface::Ptr display,
                   juce::Typeface::Ptr label, juce::Typeface::Ptr labelHeavy);
juce::Font logoFont (float h);
juce::Font displayFont (float h);
juce::Font labelFont (float h);
juce::Font heavyFont (float h);
void setExtraTypefaces (juce::Typeface::Ptr wideFace, juce::Typeface::Ptr toyFace);
juce::Font wideFont (float h);
juce::Font toyFont (float h);

//==============================================================================
// Layout
enum class Kind { Knob, Selector, Toggle, Stepped, Number };

struct ControlLayout
{
    Params::Index param;
    const char* label;
    Kind kind;
    juce::Rectangle<float> widget;
    juce::Rectangle<float> labelArea;
};

struct SectionLayout
{
    const char* title;
    int lamp;
    juce::Rectangle<float> box;
    std::vector<ControlLayout> controls;
    juce::Point<float> lampCentre() const { return { box.getRight() - 18.0f, box.getY() }; }
};

const std::vector<SectionLayout>& sections();
void drawSectionFrame (juce::Graphics&, const SectionLayout&);

// the patch matrix
const juce::Rectangle<float> matrixBox   { 46.0f, 92.0f, 570.0f, 560.0f };
const juce::Rectangle<float> matrixPlate { 54.0f, 106.0f, 554.0f, 538.0f };
constexpr float pinPitch = 24.0f;
constexpr float gridX = 184.0f, gridY = 232.0f;              // top-left of the 16 x 16 holes
juce::Point<float> holeCentre (int src, int dst);           // row = source, column = destination
juce::Rectangle<float> matrixBoard();

// the other panels
const juce::Rectangle<float> scopeBox    { 628.0f, 92.0f, 446.0f, 290.0f };
const juce::Rectangle<float> scopeScreen { 650.0f, 116.0f, 402.0f, 232.0f };
const juce::Rectangle<float> joystickBox { 628.0f, 396.0f, 446.0f, 256.0f };
const juce::Rectangle<float> joystickWell { 662.0f, 448.0f, 152.0f, 152.0f };
const juce::Rectangle<float> seqBox      { 46.0f, 1208.0f, 600.0f, 238.0f };
const juce::Rectangle<float> seqStepArea { 60.0f, 1326.0f, 572.0f, 112.0f };
const juce::Rectangle<float> envTrigger  { 538.0f, 1090.0f, 46.0f, 46.0f };
const juce::Point<float>     envLamp     { 561.0f, 1064.0f };
const juce::Rectangle<float> patchLcd    { W - 350.0f, 22.0f, 230.0f, 28.0f };
const juce::Point<float>     powerLamp   { W - 84.0f, 31.0f };

// one sequencer step: its pitch knob, its lamp and its on/off key
juce::Rectangle<float> stepKnob (int step);
juce::Point<float> stepLamp (int step);
juce::Rectangle<float> stepKey (int step);

//==============================================================================
// Drawing
void setSignature (juce::Image signatureInk);
void paintTextures (juce::Image& img, float scale);
void drawBackground (juce::Graphics&);

void drawKnobBase (juce::Graphics&, juce::Rectangle<float> square);
void drawKnobPointer (juce::Graphics&, juce::Rectangle<float> square, float pos);
void selectorParts (juce::Rectangle<float> bounds, juce::Rectangle<float>& window, juce::Rectangle<float>& knob);
void drawSelector (juce::Graphics&, juce::Rectangle<float> bounds, int index, int numSteps, const juce::String& text);
void drawToggle (juce::Graphics&, juce::Rectangle<float> area, bool on);
void setToggleArt (juce::Image off, juce::Image on);   // photographic switch art: washer centred, washer radius 80 px
void drawLamp (juce::Graphics&, juce::Point<float> centre, float radius, bool on, juce::Colour colour);
void drawRubberButton (juce::Graphics&, juce::Rectangle<float> area, bool down, const juce::String& text);
void drawRedButton (juce::Graphics&, juce::Rectangle<float> area, bool down);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);

// LCD glass + seven-segment numbers
void drawLcdGlass (juce::Graphics&, juce::Rectangle<float> r, bool lit);
void drawLcdNumber (juce::Graphics&, juce::Rectangle<float> area, const juce::String& digits, int cells, float digitH, float alpha = 1.0f);
void drawLcdText (juce::Graphics&, const juce::String& t, juce::Rectangle<float> r, float size,
                  juce::Justification j = juce::Justification::centredLeft, float alpha = 1.0f);

// the matrix: pins on top of the board drawn in the background
struct MatrixView
{
    int pins[Matrix::size][Matrix::size] {};
    int hoverSrc = -1, hoverDst = -1;
};
void drawMatrix (juce::Graphics&, const MatrixView&);

// joystick: x, y in -1..1
void drawJoystick (juce::Graphics&, float x, float y, bool held);

// oscilloscope: the latest samples, oldest first
void drawScope (juce::Graphics&, const float* samples, int count, bool live);

// sequencer step keys and lamps
void drawStepKey (juce::Graphics&, int step, bool on, bool playing, bool inRange, bool hover);

void drawPatchName (juce::Graphics&, const juce::String& name, bool hover);
}
