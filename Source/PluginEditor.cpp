#include "PluginEditor.h"
#include "BinaryData.h"
#include "Patches.h"

namespace
{
juce::Typeface::Ptr tf (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); }

void loadArtOnce()
{
    static bool done = false;
    if (done) return;
    done = true;
    Skin::setTypefaces (tf (BinaryData::bitter_italic_ttf, BinaryData::bitter_italic_ttfSize),
                        tf (BinaryData::anton_ttf, BinaryData::anton_ttfSize),
                        tf (BinaryData::montserrat_semibold_ttf, BinaryData::montserrat_semibold_ttfSize),
                        tf (BinaryData::montserrat_extrabold_ttf, BinaryData::montserrat_extrabold_ttfSize));
    Skin::setExtraTypefaces (tf (BinaryData::archivo_black_ttf, BinaryData::archivo_black_ttfSize), nullptr);
    Skin::setToggleArt (juce::ImageCache::getFromMemory (BinaryData::art_toggle_off_png, BinaryData::art_toggle_off_pngSize),
                        juce::ImageCache::getFromMemory (BinaryData::art_toggle_on_png, BinaryData::art_toggle_on_pngSize));
}

float physicalScale (juce::Graphics& g)
{
    return juce::jlimit (0.5f, 6.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
}

// set a parameter from the panel as one complete move, so Logic records it once
void setParam (juce::RangedAudioParameter& p, float value)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.convertTo0to1 (value));
    p.endChangeGesture();
}
} // namespace

//==============================================================================
PutneyLookAndFeel::PutneyLookAndFeel()
{
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xff0b0a09));
    setColour (juce::BubbleComponent::outlineColourId, Skin::Col::amber.withAlpha (0.6f));
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff0b0a09));
    setColour (juce::TooltipWindow::outlineColourId, Skin::Col::amber.withAlpha (0.6f));
    setColour (juce::TooltipWindow::textColourId, Skin::Col::amber);
    setColour (juce::Slider::textBoxTextColourId, Skin::Col::amber);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1916));
    setColour (juce::PopupMenu::textColourId, Skin::Col::legend);
    setColour (juce::PopupMenu::headerTextColourId, Skin::Col::legendDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Skin::Col::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff1b1916));
}

void PutneyLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& slider)
{
    const juce::Rectangle<float> r ((float) x, (float) y, (float) w, (float) h);
    if (slider.getProperties()["selector"])
    {
        const auto value = slider.getValue();
        const int steps = (int) std::round (slider.getMaximum() - slider.getMinimum()) + 1;
        Skin::drawSelector (g, r, (int) std::round (value - slider.getMinimum()), steps, slider.getTextFromValue (value).toUpperCase());
        return;
    }
    const float side = juce::jmin (r.getWidth(), r.getHeight());
    const auto sq = r.withSizeKeepingCentre (side, side);
    const float scale = physicalScale (g);
    const int px = juce::roundToInt (side * scale);
    auto& img = knobCache[px];
    if (img.isNull())
    {
        img = juce::Image (juce::Image::ARGB, px, px, true);
        juce::Graphics kg (img);
        kg.addTransform (juce::AffineTransform::scale ((float) px / side));
        Skin::drawKnobBase (kg, { 0.0f, 0.0f, side, side });
    }
    g.setOpacity (1.0f);
    g.drawImage (img, sq);
    Skin::drawKnobPointer (g, sq, pos);
}

void PutneyLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    Skin::drawToggle (g, b.getLocalBounds().toFloat(), b.getToggleState());
}

void PutneyLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool down)
{
    Skin::drawRubberButton (g, b.getLocalBounds().toFloat().reduced (2.0f, 1.0f), down, b.getButtonText());
}

//==============================================================================
SelectorSlider::SelectorSlider()
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    getProperties().set ("selector", true);
    setMouseDragSensitivity (160);
}

void SelectorSlider::mouseDown (const juce::MouseEvent& e)
{
    juce::Rectangle<float> window, knob;
    Skin::selectorParts (getLocalBounds().toFloat(), window, knob);
    if (e.mods.isPopupMenu() || window.contains (e.position))
    {
        juce::PopupMenu menu;
        const int steps = (int) std::round (getMaximum() - getMinimum()) + 1;
        for (int i = 0; i < steps; ++i)
        {
            const double v = getMinimum() + i;
            menu.addItem (i + 1, getTextFromValue (v), true, std::abs (getValue() - v) < 0.5);
        }
        juce::Component::SafePointer<SelectorSlider> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int result)
        {
            if (safe != nullptr && result > 0) safe->setValue (safe->getMinimum() + result - 1, juce::sendNotificationSync);
        });
        return;
    }
    juce::Slider::mouseDown (e);
}

//==============================================================================
NumberBox::NumberBox (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float) { repaint(); }, nullptr)
{
    minus.setButtonText ("-");
    plus.setButtonText ("+");
    for (auto* b : { &minus, &plus })
    {
        b->setRepeatSpeed (380, 70);
        b->setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (*b);
    }
    minus.onClick = [this] { step (-1); };
    plus.onClick = [this] { step (1); };
    attachment.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

int NumberBox::value() const { return juce::roundToInt (param.convertFrom0to1 (param.getValue())); }

void NumberBox::setValue (int v)
{
    const auto& r = param.getNormalisableRange();
    attachment.setValueAsCompleteGesture ((float) juce::jlimit ((int) r.start, (int) r.end, v));
}

void NumberBox::step (int d) { setValue (value() + d); }

void NumberBox::resized()
{
    auto b = getLocalBounds().toFloat();
    lcd = b.removeFromTop (30.0f).reduced (3.0f, 2.0f);
    b.removeFromTop (6.0f);
    auto left = b.removeFromLeft (b.getWidth() * 0.5f);
    minus.setBounds (left.reduced (2.0f, 0.0f).toNearestInt());
    plus.setBounds (b.reduced (2.0f, 0.0f).toNearestInt());
}

void NumberBox::paint (juce::Graphics& g)
{
    Skin::drawLcdGlass (g, lcd, true);
    Skin::drawLcdNumber (g, lcd.reduced (5.0f, 3.0f), juce::String (value()), 3, 18.0f, 1.0f);
}

void NumberBox::mouseDown (const juce::MouseEvent&) { dragStart = value(); }
void NumberBox::mouseDrag (const juce::MouseEvent& e) { setValue (dragStart - e.getDistanceFromDragStartY() / 6); }
void NumberBox::mouseDoubleClick (const juce::MouseEvent&) { attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }
void NumberBox::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { step (w.deltaY > 0 ? 1 : (w.deltaY < 0 ? -1 : 0)); }

//==============================================================================
MatrixPanel::MatrixPanel (PutneyProcessor& p) : processor (p)
{
    setBounds (Skin::matrixPlate.toNearestInt());
    refresh();
}

void MatrixPanel::refresh()
{
    for (int s = 0; s < Matrix::size; ++s)
        for (int d = 0; d < Matrix::size; ++d)
            view.pins[s][d] = processor.board.get (s, d);
    repaint();
}

void MatrixPanel::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    Skin::drawMatrix (g, view);
}

bool MatrixPanel::holeAt (juce::Point<float> local, int& src, int& dst) const
{
    const auto p = local + getPosition().toFloat();
    dst = (int) std::floor ((p.x - Skin::gridX) / Skin::pinPitch);
    src = (int) std::floor ((p.y - Skin::gridY) / Skin::pinPitch);
    return src >= 0 && src < Matrix::size && dst >= 0 && dst < Matrix::size;
}

void MatrixPanel::mouseMove (const juce::MouseEvent& e)
{
    int s = -1, d = -1;
    if (! holeAt (e.position, s, d)) s = d = -1;
    if (s != view.hoverSrc || d != view.hoverDst)
    {
        view.hoverSrc = s; view.hoverDst = d;
        setMouseCursor (s >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        if (s >= 0)
        {
            static const char* colours[] { "", "IVORY", "RED", "GREEN" };
            const int pin = processor.board.get (s, d);
            setTooltip (juce::String (Matrix::sourceNames[s]) + "  >  " + Matrix::destNames[d] + (pin ? "   (" + juce::String (colours[pin]) + " PIN)" : juce::String()));
        }
        else setTooltip ({});
        repaint();
    }
}

void MatrixPanel::mouseExit (const juce::MouseEvent&)
{
    view.hoverSrc = view.hoverDst = -1;
    repaint();
}

void MatrixPanel::mouseDown (const juce::MouseEvent& e)
{
    int s, d;
    if (! holeAt (e.position, s, d)) return;
    const int now = processor.board.get (s, d);
    int next;
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) next = Matrix::None;
    else next = now == Matrix::None ? Matrix::Ivory : now == Matrix::Ivory ? Matrix::Red : now == Matrix::Red ? Matrix::Green : Matrix::Ivory;
    processor.board.set (s, d, next);
    refresh();
    mouseMove (e);
}

//==============================================================================
JoystickPanel::JoystickPanel (PutneyProcessor& p)
    : processor (p), px (p.apvts.getParameter (Params::id (Params::joyX))), py (p.apvts.getParameter (Params::id (Params::joyY)))
{
    setBounds (Skin::joystickWell.toNearestInt());
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    refresh();
}

void JoystickPanel::refresh()
{
    const float nx = processor.raw (Params::joyX), ny = processor.raw (Params::joyY);
    if (std::abs (nx - x) > 0.001f || std::abs (ny - y) > 0.001f) { x = nx; y = ny; repaint(); }
}

void JoystickPanel::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    Skin::drawJoystick (g, x, y, held);
}

void JoystickPanel::moveTo (juce::Point<float> local)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float nx = juce::jlimit (-1.0f, 1.0f, (local.x - c.x) / 44.0f);
    const float ny = juce::jlimit (-1.0f, 1.0f, (c.y - local.y) / 44.0f);
    px->setValueNotifyingHost (px->convertTo0to1 (nx));
    py->setValueNotifyingHost (py->convertTo0to1 (ny));
    x = nx; y = ny;
    repaint();
}

void JoystickPanel::mouseDown (const juce::MouseEvent& e)
{
    held = true;
    px->beginChangeGesture(); py->beginChangeGesture();
    moveTo (e.position);
}
void JoystickPanel::mouseDrag (const juce::MouseEvent& e) { moveTo (e.position); }
void JoystickPanel::mouseUp (const juce::MouseEvent&)
{
    held = false;
    px->endChangeGesture(); py->endChangeGesture();
    repaint();
}
void JoystickPanel::mouseDoubleClick (const juce::MouseEvent&)
{
    setParam (*px, 0.0f); setParam (*py, 0.0f);
    x = y = 0.0f;
    repaint();
}

//==============================================================================
void ScopePanel::capture()
{
    // the newest 2048 samples; find a rising zero crossing so the trace stands still
    auto& e = processor.engine;
    const int end = e.scopeWrite.load();
    constexpr int window = 600, look = 1400;
    int start = (end - window - look + PutneyEngine::scopeSize) % PutneyEngine::scopeSize;
    float peak = 0.0f;
    for (int i = 0; i < look; ++i)
    {
        const int a = (start + i) % PutneyEngine::scopeSize, b = (a + 1) % PutneyEngine::scopeSize;
        peak = juce::jmax (peak, std::abs (e.scope[a]));
        if (e.scope[a] <= 0.0f && e.scope[b] > 0.0f) { start = b; break; }
    }
    for (int i = 0; i < window; ++i)
    {
        const float v = e.scope[(start + i) % PutneyEngine::scopeSize];
        shown[i] = v;
        peak = juce::jmax (peak, std::abs (v));
    }
    live = peak > 0.0005f;
    repaint();
}

void ScopePanel::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    Skin::drawScope (g, shown, 600, live);
}

//==============================================================================
StepKeys::StepKeys (PutneyProcessor& p) : processor (p)
{
    setBounds (Skin::seqStepArea.withTrimmedTop (36.0f).toNearestInt());
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    refresh();
}

void StepKeys::refresh()
{
    bool changed = false;
    const int nowPlaying = processor.engine.seqStepShown.load();
    const int nowSteps = juce::roundToInt (processor.raw (Params::seqSteps));
    if (nowPlaying != playing || nowSteps != steps) { playing = nowPlaying; steps = nowSteps; changed = true; }
    for (int k = 0; k < 16; ++k)
    {
        const bool o = processor.raw (Params::seqGate1 + k) > 0.5f;
        if (o != on[k]) { on[k] = o; changed = true; }
    }
    if (changed) repaint();
}

void StepKeys::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::translation ((float) -getX(), (float) -getY()));
    for (int k = 0; k < 16; ++k)
        Skin::drawStepKey (g, k, on[k], k == playing, k < steps, k == hover);
}

int StepKeys::keyAt (juce::Point<float> local) const
{
    const auto p = local + getPosition().toFloat();
    for (int k = 0; k < 16; ++k)
        if (Skin::stepKey (k).expanded (4.0f, 6.0f).contains (p)) return k;
    return -1;
}

void StepKeys::mouseDown (const juce::MouseEvent& e)
{
    const int k = keyAt (e.position);
    if (k < 0) return;
    if (auto* p = processor.apvts.getParameter (Params::id (Params::seqGate1 + k)))
        setParam (*p, on[k] ? 0.0f : 1.0f);
    refresh();
}

void StepKeys::mouseMove (const juce::MouseEvent& e)
{
    const int k = keyAt (e.position);
    if (k != hover) { hover = k; repaint(); }
}

//==============================================================================
void TriggerButton::paint (juce::Graphics& g)
{
    Skin::drawRedButton (g, getLocalBounds().toFloat(), down);
}

void TriggerButton::mouseDown (const juce::MouseEvent&)
{
    down = true;
    processor.engine.triggerEnvelope();
    repaint();
}

//==============================================================================
FrontPanel::FrontPanel (PutneyProcessor& p)
    : processor (p), matrix (p), joystick (p), scope (p), stepKeys (p), trigger (p)
{
    loadArtOnce();
    Skin::setSignature (juce::ImageCache::getFromMemory (BinaryData::signature_png, BinaryData::signature_pngSize));
    setLookAndFeel (&lnf);
    setSize ((int) Skin::W, (int) Skin::H);
    setOpaque (true);

    auto addKnob = [this] (Params::Index param, juce::Rectangle<float> where, bool selector)
    {
        const auto id = Params::id (param);
        std::unique_ptr<juce::Slider> s;
        if (selector) s = std::make_unique<SelectorSlider>();
        else
        {
            s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
            s->setPopupDisplayEnabled (true, true, this);
        }
        sliderAttachments.push_back (std::make_unique<APVTS::SliderAttachment> (processor.apvts, id, *s));
        if (auto* prm = processor.apvts.getParameter (id))
            s->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        s->setBounds (where.toNearestInt());
        addAndMakeVisible (*s);
        widgets.push_back (std::move (s));
    };

    for (const auto& section : Skin::sections())
        for (const auto& ctl : section.controls)
        {
            const auto id = Params::id (ctl.param);
            if (ctl.kind == Skin::Kind::Toggle)
            {
                auto t = std::make_unique<juce::ToggleButton>();
                buttonAttachments.push_back (std::make_unique<APVTS::ButtonAttachment> (processor.apvts, id, *t));
                t->setBounds (ctl.widget.toNearestInt());
                addAndMakeVisible (*t);
                widgets.push_back (std::move (t));
            }
            else if (ctl.kind == Skin::Kind::Number)
            {
                auto nb = std::make_unique<NumberBox> (*processor.apvts.getParameter (id));
                nb->setBounds (ctl.widget.toNearestInt());
                addAndMakeVisible (*nb);
                widgets.push_back (std::move (nb));
            }
            else
                addKnob (ctl.param, ctl.widget, ctl.kind == Skin::Kind::Selector);
        }

    // the sixteen little step-pitch knobs
    for (int k = 0; k < 16; ++k)
        addKnob ((Params::Index) (Params::seqPitch1 + k), Skin::stepKnob (k), false);

    addAndMakeVisible (matrix);
    addAndMakeVisible (joystick);
    scope.setBounds (Skin::scopeScreen.toNearestInt());
    addAndMakeVisible (scope);
    addAndMakeVisible (stepKeys);
    trigger.setBounds (Skin::envTrigger.toNearestInt());
    addAndMakeVisible (trigger);

    patchArea.setBounds (Skin::patchLcd.toNearestInt());
    patchArea.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    patchArea.onClick = [this] { showPatchMenu(); };
    addAndMakeVisible (patchArea);
}

FrontPanel::~FrontPanel()
{
    Skin::setSignature ({});
    setLookAndFeel (nullptr);
}

juce::String FrontPanel::patchName() const
{
    auto name = processor.getProgramName (processor.getCurrentProgram());
    if (processor.board.version.load() != boardVersionAtLoad) name << " *";   // pins changed since it was loaded
    return name;
}

void FrontPanel::showPatchMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("PATCH CHARTS");
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        m.addItem (i + 1, processor.getProgramName (i), true, i == processor.getCurrentProgram());
    m.addSeparator();
    m.addItem (1000, "PULL OUT ALL PINS");
    juce::Component::SafePointer<FrontPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patchArea), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        if (r == 1000) safe->processor.board.clear();
        else safe->processor.setCurrentProgram (r - 1);
        safe->tick();
    });
}

void FrontPanel::paint (juce::Graphics& g)
{
    const float ps = physicalScale (g);
    if (background.isNull() || ps > backgroundScale * 1.02f || ps < backgroundScale * 0.7f)
    {
        backgroundScale = juce::jlimit (0.5f, 4.0f, ps);
        background = juce::Image (juce::Image::ARGB, (int) (Skin::W * backgroundScale), (int) (Skin::H * backgroundScale), true);
        Skin::paintTextures (background, backgroundScale);
        juce::Graphics bg (background);
        bg.addTransform (juce::AffineTransform::scale (backgroundScale));
        Skin::drawBackground (bg);
    }
    g.setOpacity (1.0f);
    g.drawImage (background, juce::Rectangle<float> (0.0f, 0.0f, Skin::W, Skin::H));
    Skin::drawLamp (g, Skin::powerLamp, 6.0f, true, Skin::Col::lampRed);
    Skin::drawLamp (g, Skin::envLamp, 5.0f, envLampOn, Skin::Col::lampRed);
    Skin::drawPatchName (g, patchName(), false);
}

void FrontPanel::tick()
{
    ++frame;
    // a patch chart was loaded (or the session restored): take note of its pins
    const int pv = processor.patchVersion.load();
    if (pv != lastPatchVersion)
    {
        lastPatchVersion = pv;
        boardVersionAtLoad = processor.board.version.load();
        repaint (Skin::patchLcd.expanded (4.0f).toNearestInt());
    }
    const int bv = processor.board.version.load();
    if (bv != lastBoardVersion)
    {
        lastBoardVersion = bv;
        matrix.refresh();
        repaint (Skin::patchLcd.expanded (4.0f).toNearestInt());
    }
    joystick.refresh();
    stepKeys.refresh();
    if (frame % 2 == 0) scope.capture();

    const bool lamp = processor.engine.envShown.load() > 0.08f;
    if (lamp != envLampOn)
    {
        envLampOn = lamp;
        repaint (juce::Rectangle<float> (16.0f, 16.0f).withCentre (Skin::envLamp).toNearestInt());
    }
}

//==============================================================================
PutneyEditor::PutneyEditor (PutneyProcessor& p)
    : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) Skin::W / (double) Skin::H);
    setResizeLimits ((int) (Skin::W * 0.45f), (int) (Skin::H * 0.45f), (int) (Skin::W * 1.4f), (int) (Skin::H * 1.4f));
    setSize ((int) (Skin::W * 0.6f), (int) (Skin::H * 0.6f));   // fits a laptop screen; drag the corner to make it bigger
    startTimerHz (60);
}

PutneyEditor::~PutneyEditor()
{
    stopTimer();
}

void PutneyEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / Skin::W));
}
