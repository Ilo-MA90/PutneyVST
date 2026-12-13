#include "Skin.h"
#include <optional>

namespace Skin
{
namespace
{
constexpr float startAngle = juce::MathConstants<float>::pi * 1.2f;
constexpr float endAngle   = juce::MathConstants<float>::pi * 2.8f;
constexpr float lightAngle = -0.75f;   // light comes from the top left

juce::Typeface::Ptr tfLogo, tfDisplay, tfLabel, tfHeavy, tfWide, tfToy;
juce::Image signatureImage;

//==============================================================================
// Tiny noise toolkit for the textures (deterministic, so the panel looks the same every time).
float hash2 (int x, int y)
{
    juce::uint32 h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise (float x, float y)
{
    const float fx = std::floor (x), fy = std::floor (y);
    const int xi = (int) fx, yi = (int) fy;
    float tx = x - fx, ty = y - fy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const float a = hash2 (xi, yi), b = hash2 (xi + 1, yi), c = hash2 (xi, yi + 1), d = hash2 (xi + 1, yi + 1);
    return a + (b - a) * tx + (c - a) * ty + (a - b - c + d) * tx * ty;
}

float fbm (float x, float y, int octaves = 4)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o)
    {
        sum += valueNoise (x, y) * amp;
        norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}

juce::Colour blendColour (juce::Colour a, juce::Colour b, float t) { return a.interpolatedWith (b, juce::jlimit (0.0f, 1.0f, t)); }

juce::Font makeFont (juce::Typeface::Ptr tf, float h, bool boldFallback)
{
    if (tf != nullptr)
        return juce::Font (juce::FontOptions (tf).withHeight (h));
    return juce::Font (juce::FontOptions (h, boldFallback ? juce::Font::bold : juce::Font::plain));
}

juce::Point<float> polar (juce::Point<float> c, float r, float a)
{
    return { c.x + r * std::sin (a), c.y - r * std::cos (a) };
}

float textWidth (const juce::Font& f, const juce::String& t)
{
    return juce::GlyphArrangement::getStringWidth (f, t);
}

void drawKnobScale (juce::Graphics& g, juce::Rectangle<float> sq)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    for (int i = 0; i <= 20; ++i)
    {
        const bool major = i % 2 == 0;
        const float a = startAngle + (endAngle - startAngle) * (float) i / 20.0f;
        const auto p1 = polar (c, S * 0.395f, a);
        const auto p2 = polar (c, S * (major ? 0.445f : 0.425f), a);
        g.setColour (Col::ink.withAlpha (major ? 0.85f : 0.5f));
        g.drawLine ({ p1, p2 }, major ? 1.3f : 0.8f);
    }
    if (S >= 56.0f)
    {
        g.setFont (labelFont (juce::jmax (6.5f, S * 0.095f)));
        g.setColour (Col::inkDim);
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
            const auto p = polar (c, S * 0.505f, a);
            g.drawText (juce::String (i), juce::Rectangle<float> (14.0f, 10.0f).withCentre (p),
                        juce::Justification::centred, false);
        }
    }
}

void engraveText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                  juce::Colour c, juce::Justification j = juce::Justification::centred)
{
    g.setFont (f);
    const bool darkInk = c.getPerceivedBrightness() < 0.5f;
    g.setColour (darkInk ? juce::Colour (0xfff4efe0).withAlpha (0.35f) : juce::Colours::black.withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.0f), j, false);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

using Rows = std::vector<std::vector<std::tuple<Params::Index, const char*, Kind>>>;

SectionLayout makeSectionIn (const char* title, int lamp, juce::Rectangle<float> box, juce::Rectangle<float> content, Rows rows)
{
    SectionLayout s { title, lamp, box, {} };
    const float rowH = content.getHeight() / (float) juce::jmax ((size_t) 1, rows.size());

    for (auto& row : rows)
    {
        auto rowRect = content.removeFromTop (rowH);
        const float cellW = rowRect.getWidth() / (float) row.size();
        for (auto& [param, label, kind] : row)
        {
            auto cell = rowRect.removeFromLeft (cellW);
            auto labelArea = cell.removeFromBottom (14.0f);
            juce::Rectangle<float> widget;
            if (kind == Kind::Knob)
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight(), 92.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            else if (kind == Kind::Stepped)
            {
                // a little smaller, to leave room for the position names round it
                const float side = juce::jmin (cell.getWidth() - 30.0f, cell.getHeight() - 30.0f, 88.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            else if (kind == Kind::Selector)
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight() - 19.0f, 86.0f);
                const float w = juce::jmax (side, juce::jmin (cell.getWidth() - 4.0f, 88.0f));
                widget = cell.withSizeKeepingCentre (w, side + 19.0f);
            }
            else if (kind == Kind::Number)
            {
                // LCD readout with - and + keys under it
                widget = cell.withSizeKeepingCentre (juce::jmin (cell.getWidth() - 10.0f, 78.0f), 60.0f);
            }
            else
            {
                const float side = juce::jmin (cell.getWidth(), cell.getHeight() - 22.0f, 52.0f);
                widget = cell.withSizeKeepingCentre (side, side);
            }
            s.controls.push_back ({ param, label, kind, widget, labelArea });
        }
    }
    return s;
}

SectionLayout makeSection (const char* title, int lamp, juce::Rectangle<float> box, Rows rows)
{
    return makeSectionIn (title, lamp, box, { box.getX() + 8.0f, box.getY() + 16.0f, box.getWidth() - 16.0f, box.getHeight() - 24.0f }, std::move (rows));
}

const juce::StringArray* stepNames (Params::Index p)
{
    using namespace Params;
    switch (p)
    {
        case voiceMode: return &voiceModeNames;
        default:        return nullptr;
    }
}
} // namespace

//==============================================================================
void setTypefaces (juce::Typeface::Ptr logoItalic, juce::Typeface::Ptr display,
                   juce::Typeface::Ptr label, juce::Typeface::Ptr labelHeavy)
{
    tfLogo = logoItalic; tfDisplay = display; tfLabel = label; tfHeavy = labelHeavy;
}

juce::Font logoFont (float h)    { return makeFont (tfLogo, h, true); }

juce::Font displayFont (float h) { return makeFont (tfDisplay, h, true); }

juce::Font labelFont (float h)   { return makeFont (tfLabel, h, false); }

juce::Font heavyFont (float h)   { return makeFont (tfHeavy, h, true); }
void setExtraTypefaces (juce::Typeface::Ptr wideFace, juce::Typeface::Ptr toyFace) { tfWide = wideFace; tfToy = toyFace; }
juce::Font wideFont (float h)    { return makeFont (tfWide, h, true).withHorizontalScale (1.28f); }
juce::Font toyFont (float h)     { return makeFont (tfToy, h, true); }
void selectorParts (juce::Rectangle<float> b, juce::Rectangle<float>& window, juce::Rectangle<float>& knob)
{
    window = b.removeFromTop (16.0f);
    window = window.withSizeKeepingCentre (juce::jmin (window.getWidth(), 88.0f), window.getHeight());
    b.removeFromTop (3.0f);
    const float side = juce::jmin (b.getWidth(), b.getHeight());
    knob = juce::Rectangle<float> (side, side).withCentre ({ b.getCentreX(), b.getY() + side * 0.5f });
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    // tri-wing: a nickel pan head with three slots at 120 degrees
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c.translated (0.3f, 0.9f)));
    juce::ColourGradient head (juce::Colour (0xfff2f1ec), c.x - r * 0.5f, c.y - r * 0.7f, juce::Colour (0xff6f6c66), c.x + r * 0.7f, c.y + r * 0.9f, true);
    head.addColour (0.55, juce::Colour (0xffb9b6ae));
    g.setGradientFill (head);
    g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c), juce::jmax (0.5f, r * 0.08f));

    juce::Path wings;
    for (int k = 0; k < 3; ++k)
    {
        const float a = angle + (float) k * juce::MathConstants<float>::twoPi / 3.0f;
        const juce::Point<float> dir (std::sin (a), -std::cos (a));
        const juce::Point<float> side (-dir.y, dir.x);
        const auto tip = c + dir * (r * 0.72f);
        const float w = r * 0.17f;
        juce::Path wing;
        wing.startNewSubPath (c + side * w);
        wing.lineTo (tip + side * (w * 0.8f));
        wing.lineTo (tip - side * (w * 0.8f));
        wing.lineTo (c - side * w);
        wing.closeSubPath();
        wings.addPath (wing);
    }
    wings.addEllipse (juce::Rectangle<float> (r * 0.42f, r * 0.42f).withCentre (c));
    wings.setUsingNonZeroWinding (true);
    g.setColour (juce::Colours::white.withAlpha (0.55f));            // lit lower lip of the recess
    g.fillPath (wings, juce::AffineTransform::translation (r * 0.06f, r * 0.1f));
    g.setColour (juce::Colour (0xff1b1a18));
    g.fillPath (wings);
}

void drawLamp (juce::Graphics& g, juce::Point<float> c, float r, bool on, juce::Colour colour)
{
    if (on)
    {
        juce::ColourGradient halo (colour.withAlpha (0.45f), c.x, c.y, colour.withAlpha (0.0f), c.x + r * 3.4f, c.y, true);
        g.setGradientFill (halo);
        g.fillEllipse (juce::Rectangle<float> (r * 6.8f, r * 6.8f).withCentre (c));
    }
    // chrome bezel
    juce::ColourGradient bez (Col::silverHi, c.x, c.y - r * 1.5f, Col::silverLo.darker (0.5f), c.x, c.y + r * 1.5f, false);
    g.setGradientFill (bez);
    g.fillEllipse (juce::Rectangle<float> (r * 2.9f, r * 2.9f).withCentre (c));
    g.setColour (juce::Colour (0xff0e0d0c));
    g.fillEllipse (juce::Rectangle<float> (r * 2.3f, r * 2.3f).withCentre (c));

    // jewel
    const auto jewel = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
    if (on)
    {
        juce::ColourGradient jg (juce::Colour (0xfffff3d6), c.x - r * 0.3f, c.y - r * 0.35f,
                                 colour.darker (0.5f), c.x + r, c.y + r, true);
        jg.addColour (0.35, colour.brighter (0.3f));
        g.setGradientFill (jg);
    }
    else
    {
        juce::ColourGradient jg (colour.darker (1.6f), c.x - r * 0.3f, c.y - r * 0.35f,
                                 colour.darker (4.0f), c.x + r, c.y + r, true);
        g.setGradientFill (jg);
    }
    g.fillEllipse (jewel);

    // facets + specular
    g.setColour (juce::Colours::white.withAlpha (on ? 0.18f : 0.08f));
    for (int k = 0; k < 6; ++k)
    {
        const float a = (float) k * juce::MathConstants<float>::pi / 3.0f;
        g.drawLine ({ c, polar (c, r * 0.95f, a) }, 0.5f);
    }
    g.setColour (juce::Colours::white.withAlpha (on ? 0.7f : 0.3f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.55f, r * 0.4f).withCentre (c.translated (-r * 0.35f, -r * 0.45f)));
}

void drawSelector (juce::Graphics& g, juce::Rectangle<float> bounds, int index, int numSteps, const juce::String& text)
{
    juce::Rectangle<float> win, sq;
    selectorParts (bounds, win, sq);

    // backlit display window
    g.setColour (juce::Colour (0xff070605));
    g.fillRoundedRectangle (win, 3.0f);
    juce::ColourGradient inner (juce::Colours::black.withAlpha (0.8f), 0.0f, win.getY(),
                                juce::Colours::transparentBlack, 0.0f, win.getY() + 6.0f, false);
    g.setGradientFill (inner);
    g.fillRoundedRectangle (win, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (win.expanded (0.5f), 3.0f, 0.8f);
    g.setFont (heavyFont (10.0f));
    g.setColour (Col::amber.withAlpha (0.35f));
    g.drawText (text, win.translated (0.0f, 0.5f).expanded (1.0f, 0.0f), juce::Justification::centred, true);
    g.setColour (Col::amber);
    g.drawText (text, win, juce::Justification::centred, true);

    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const int n = juce::jmax (2, numSteps);
    const auto stepAngle = [&] (int k) { return startAngle + (endAngle - startAngle) * (float) k / (float) (n - 1); };

    // position dots
    for (int k = 0; k < n; ++k)
    {
        const auto p = polar (c, S * 0.47f, stepAngle (k));
        const float dr = juce::jmax (1.6f, S * 0.024f);
        if (k == index)
        {
            g.setColour (Col::amber.withAlpha (0.3f));
            g.fillEllipse (juce::Rectangle<float> (dr * 5.0f, dr * 5.0f).withCentre (p));
            g.setColour (Col::amber);
        }
        else
        {
            g.setColour (Col::ink.withAlpha (0.55f));
        }
        g.fillEllipse (juce::Rectangle<float> (dr * 2.0f, dr * 2.0f).withCentre (p));
    }

    // the same knurled Moog-style knob as the dials, pointing at the chosen step
    const float a = stepAngle (juce::jlimit (0, n - 1, index));
    drawKnobBase (g, sq);
    drawKnobPointer (g, sq, (a - startAngle) / (endAngle - startAngle));
}

// scratches and pitting on old worn metal, clipped to a shape
void wearMetal (juce::Graphics& g, const juce::Path& shape, int seed, float size, float amount = 1.0f)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (shape);
    const auto r = shape.getBounds();
    const int n = (int) (r.getWidth() * r.getHeight() * 0.06f * amount) + 6;
    for (int i = 0; i < n; ++i)
    {
        const float x = r.getX() + hash2 (seed + i, 31) * r.getWidth(), y = r.getY() + hash2 (seed + i, 37) * r.getHeight();
        const float k = hash2 (seed + i, 41);
        if (k > 0.72f)   // fine scratch
        {
            const float ang = hash2 (seed + i, 43) * 3.14159f, len = size * (0.05f + 0.18f * hash2 (seed + i, 47));
            g.setColour ((hash2 (seed + i, 53) > 0.5f ? juce::Colour (0xfff1e9d8) : juce::Colour (0xff1e1a14)).withAlpha (0.18f + 0.2f * hash2 (seed + i, 59)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.45f);
        }
        else             // pit or speck of tarnish
        {
            const float d = 0.4f + size * 0.012f * hash2 (seed + i, 61);
            g.setColour ((k > 0.6f ? juce::Colour (0xffe8dfcc) : juce::Colour (0xff2a2116)).withAlpha (0.15f + 0.25f * hash2 (seed + i, 67)));
            g.fillEllipse (x, y, d, d);
        }
    }
    juce::ColourGradient tarnish (juce::Colour (0x00000000), r.getCentreX(), r.getY(), juce::Colour (0xff4a3a22).withAlpha (0.18f * amount), r.getRight(), r.getBottom(), false);
    g.setGradientFill (tarnish);
    g.fillRect (r);
}

namespace { juce::Image toggleArt[2]; }
void setToggleArt (juce::Image off, juce::Image on) { toggleArt[0] = off; toggleArt[1] = on; }

// an old nickel bat-handle toggle: thick washer, bevelled hex nut, threaded bushing, tapered lever with a ball tip
void drawToggle (juce::Graphics& g, juce::Rectangle<float> area, bool on)
{
    const float s = juce::jmin (area.getWidth(), area.getHeight());
    const auto c = area.getCentre();
    if (const auto& art = toggleArt[on ? 1 : 0]; art.isValid())
    {
        const float k = s * 0.27f / 80.0f;                                          // the washer matches the drawn version's size
        const auto dst = juce::Rectangle<float> ((float) art.getWidth() * k, (float) art.getHeight() * k).withCentre (c);
        juce::Graphics::ScopedSaveState ss (g);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (art, dst);
        return;
    }
    const int seed = (int) (c.x * 3.0f) * 97 + (int) (c.y * 3.0f);
    const juce::Point<float> L { -0.6f, -0.8f };                                   // light from top left
    auto chrome = [] (float t) { t = 0.06f + 0.86f * t; return juce::Colour::fromFloatRGBA (t, t * 0.955f, t * 0.88f, 1.0f); };   // aged nickel, warm

    // thick washer: a dark edge below, a worn flat face
    const float rw = s * 0.27f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (rw * 2.12f, rw * 2.12f).withCentre (c.translated (s * 0.02f, s * 0.04f)));
    g.setColour (chrome (0.16f));
    g.fillEllipse (juce::Rectangle<float> (rw * 2.0f, rw * 2.0f).withCentre (c.translated (0.0f, s * 0.018f)));
    {
        juce::Path wface; wface.addEllipse (juce::Rectangle<float> (rw * 2.0f, rw * 2.0f).withCentre (c));
        juce::ColourGradient wg (chrome (0.66f), c.x - rw, c.y - rw, chrome (0.26f), c.x + rw, c.y + rw, false);
        wg.addColour (0.5, chrome (0.46f));
        g.setGradientFill (wg);
        g.fillPath (wface);
        wearMetal (g, wface, seed, s, 1.2f);
        g.setColour (chrome (0.85f).withAlpha (0.5f));
        juce::Path lip; lip.addCentredArc (c.x, c.y, rw - 0.8f, rw - 0.8f, 0.0f, -2.2f, -0.2f, true);
        g.strokePath (lip, juce::PathStrokeType (0.8f));
    }

    // hex nut: bevelled sides lit facet by facet, a broad flat top
    const float rn = s * 0.215f;
    {
        juce::Path sh; sh.addPolygon (c.translated (s * 0.02f, s * 0.035f), 6, rn, 0.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillPath (sh);
    }
    juce::Path nutAll; nutAll.addPolygon (c, 6, rn, 0.0f);
    for (int i = 0; i < 6; ++i)
    {
        const float a0 = (float) i / 6.0f * juce::MathConstants<float>::twoPi, a1 = a0 + juce::MathConstants<float>::twoPi / 6.0f;
        const float mid = 0.5f * (a0 + a1);
        const float nx = std::sin (mid), ny = -std::cos (mid);
        const float lit = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * (nx * L.x + ny * L.y) / std::hypot (L.x, L.y));
        juce::Path f;
        f.startNewSubPath (polar (c, rn, a0));
        f.lineTo (polar (c, rn, a1));
        f.lineTo (polar (c, rn * 0.8f, a1));
        f.lineTo (polar (c, rn * 0.8f, a0));
        f.closeSubPath();
        g.setColour (chrome (0.12f + 0.8f * lit * lit));
        g.fillPath (f);
    }
    juce::Path top; top.addPolygon (c, 6, rn * 0.8f, 0.0f);
    {
        juce::ColourGradient tg (chrome (0.78f), c.x - rn * 0.6f, c.y - rn * 0.7f, chrome (0.34f), c.x + rn * 0.6f, c.y + rn * 0.7f, false);
        tg.addColour (0.45, chrome (0.56f));
        g.setGradientFill (tg);
        g.fillPath (top);
    }
    wearMetal (g, nutAll, seed + 500, s, 1.4f);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.strokePath (nutAll, juce::PathStrokeType (0.6f));
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.strokePath (top, juce::PathStrokeType (0.5f));

    // a turned recess in the nut, then the threaded bushing
    const float rch = rn * 0.68f;
    g.setColour (chrome (0.2f));
    g.drawEllipse (juce::Rectangle<float> (rch * 2.0f, rch * 2.0f).withCentre (c), juce::jmax (0.8f, s * 0.016f));
    const float rb = s * 0.125f;
    for (int i = 0; i < 48; ++i)
    {
        const float a0 = (float) i / 48.0f * juce::MathConstants<float>::twoPi, a1 = a0 + juce::MathConstants<float>::twoPi / 48.0f + 0.01f;
        const float m = 0.5f * (a0 + a1);
        const float t = 0.45f + 0.3f * std::cos (2.0f * (m + 0.65f)) + 0.12f * std::cos (m + 0.65f);
        juce::Path w; w.addPieSegment (juce::Rectangle<float> (rb * 2.0f, rb * 2.0f).withCentre (c), a0, a1, 0.0f);
        g.setColour (chrome (t));
        g.fillPath (w);
    }
    for (int k = 1; k <= 3; ++k)
    {
        const float rr = rb * (0.66f + 0.11f * (float) k);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.drawEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.6f);
    }

    // the dark socket and the rounded pivot sitting in it
    const float rp = rb * 0.6f;
    g.setColour (juce::Colour (0xff060504));
    g.fillEllipse (juce::Rectangle<float> (rp * 2.35f, rp * 2.35f).withCentre (c));
    {
        const auto pr = juce::Rectangle<float> (rp * 2.0f, rp * 2.0f).withCentre (c);
        juce::ColourGradient ball (chrome (0.8f), c.x - rp * 0.4f, c.y - rp * 0.45f, chrome (0.08f), c.x + rp * 0.95f, c.y + rp * 0.95f, true);
        ball.addColour (0.35, chrome (0.5f));
        ball.addColour (0.7, chrome (0.2f));
        g.setGradientFill (ball);
        g.fillEllipse (pr);
    }

    // the lever
    const float dir = on ? -1.0f : 1.0f;
    const float len = s * 0.37f;
    const auto base = c;
    const auto tip = c.translated (0.0f, dir * len);
    const float wb = s * 0.04f, wt = s * 0.054f, rt = s * 0.078f;
    juce::Path lever;
    lever.startNewSubPath (base.x - wb, base.y);
    lever.lineTo (tip.x - wt, tip.y);
    lever.lineTo (tip.x + wt, tip.y);
    lever.lineTo (base.x + wb, base.y);
    lever.cubicTo (base.x + wb, base.y - dir * wb * 0.95f, base.x - wb, base.y - dir * wb * 0.95f, base.x - wb, base.y);
    lever.closeSubPath();
    const auto tipR = juce::Rectangle<float> (rt * 2.0f, rt * 2.0f).withCentre (tip);

    for (int k = 4; k >= 1; --k)   // soft cast shadow, falling down and right
    {
        const float o = (float) k;
        const auto sx = juce::AffineTransform::translation (s * (0.03f + 0.012f * o), s * (0.05f + 0.012f * o));
        g.setColour (juce::Colours::black.withAlpha (0.11f));
        g.fillPath (lever, sx);
        g.fillEllipse (tipR.expanded (o * 0.5f).transformedBy (sx));
    }
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (juce::Rectangle<float> (wb * 2.6f, wb * 2.0f).withCentre (base.translated (s * 0.01f, s * 0.012f)));

    juce::ColourGradient rod (chrome (0.12f), tip.x - wt, 0.0f, chrome (0.16f), tip.x + wt, 0.0f, false);
    rod.addColour (0.18, chrome (0.46f));
    rod.addColour (0.33, chrome (0.86f));
    rod.addColour (0.44, chrome (0.6f));
    rod.addColour (0.68, chrome (0.28f));
    rod.addColour (0.87, chrome (0.5f));
    g.setGradientFill (rod);
    g.fillPath (lever);
    juce::ColourGradient sink (juce::Colours::black.withAlpha (0.4f), base.x, base.y, juce::Colours::transparentBlack, base.x, base.y + dir * len * 0.22f, false);
    g.setGradientFill (sink);
    g.fillPath (lever);
    wearMetal (g, lever, seed + 900, s, 1.6f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (lever, juce::PathStrokeType (0.5f));

    // the ball tip
    juce::Path ballP; ballP.addEllipse (tipR);
    juce::ColourGradient dome (chrome (0.88f), tip.x - rt * 0.4f, tip.y - rt * 0.45f, chrome (0.1f), tip.x + rt * 0.9f, tip.y + rt * 0.9f, true);
    dome.addColour (0.35, chrome (0.55f));
    dome.addColour (0.7, chrome (0.22f));
    g.setGradientFill (dome);
    g.fillPath (ballP);
    wearMetal (g, ballP, seed + 1300, s, 2.0f);
    g.setColour (chrome (0.66f).withAlpha (0.55f));
    juce::Path rim; rim.addCentredArc (tip.x, tip.y, rt * 0.86f, rt * 0.86f, 0.0f, 1.9f, 3.0f, true);
    g.strokePath (rim, juce::PathStrokeType (juce::jmax (0.6f, s * 0.012f)));
    g.setColour (juce::Colour (0xfff4ecdc).withAlpha (0.7f));                      // softer, duller specular
    g.fillEllipse (juce::Rectangle<float> (rt * 0.46f, rt * 0.32f).withCentre (tip.translated (-rt * 0.32f, -rt * 0.4f)));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (tipR, 0.6f);
}

void drawRedButton (juce::Graphics& g, juce::Rectangle<float> area, bool down)
{
    g.setColour (juce::Colour (0xff0d0c0b));
    g.fillRoundedRectangle (area.expanded (3.0f), 6.0f);
    auto cap = area.reduced (1.0f).translated (0.0f, down ? 1.5f : 0.0f);
    juce::ColourGradient cg (juce::Colour (down ? 0xffb63721 : 0xffe5512f), 0.0f, cap.getY(),
                             juce::Colour (0xff7d1a0c), 0.0f, cap.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cap, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.1f : 0.28f));
    g.fillRoundedRectangle (cap.withHeight (cap.getHeight() * 0.35f).reduced (3.0f, 2.0f), 3.0f);
}

float dbToNeedle (float vuDb)
{
    const float lin = std::pow (10.0f, juce::jlimit (-30.0f, 6.0f, vuDb) / 20.0f);
    return (lin - 0.1f) / (std::pow (10.0f, 3.0f / 20.0f) - 0.1f);
}

//==============================================================================
void setSignature (juce::Image signatureInk) { signatureImage = signatureInk; }

//==============================================================================
// Per-pixel textures: walnut cheeks, brushed-aluminium nameplate, powder-coated faceplate.
void paintTextures (juce::Image& img, float scale)
{
    juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);
    const float inv = 1.0f / scale;

    const juce::Colour walnutDark (0xff2a150a), walnutMid (0xff5c3119), walnutLight (0xff8c5532);

    for (int py = 0; py < data.height; ++py)
    {
        const float y = (float) py * inv;
        for (int px = 0; px < data.width; ++px)
        {
            const float x = (float) px * inv;
            juce::Colour c;

            if (x < 34.0f || x > W - 34.0f)
            {
                // --- walnut: long vertical grain with flowing figure, pores and a varnish sheen
                const float u = x < 34.0f ? x : W - x;                       // 0 at the outer edge
                const float seed = x < 34.0f ? 0.0f : 57.0f;
                const float flow = fbm ((x + seed) * 0.045f, y * 0.0035f, 4) * 7.0f + 0.8f * std::sin (y * 0.009f + seed);
                const float grain = 0.5f + 0.5f * std::sin (((x + seed) * 0.55f + flow) * 2.4f);
                const float figure = fbm ((x + seed) * 0.02f, y * 0.012f, 3);
                float t = 0.25f + 0.45f * figure + 0.3f * std::pow (grain, 3.0f);
                c = t < 0.5f ? blendColour (walnutDark, walnutMid, t * 2.0f) : blendColour (walnutMid, walnutLight, (t - 0.5f) * 2.0f);
                if (hash2 ((int) ((x + seed) * 3.0f), (int) (y * 0.6f)) > 0.975f) c = c.darker (0.35f);   // pores
                const float sheen = 0.13f * std::exp (-std::pow ((u - 12.0f) / 5.0f, 2.0f));             // varnish highlight
                c = c.brighter (sheen);
                const float edge = juce::jmin (u, 34.0f - u);                                            // rounded edges
                if (edge < 4.0f) c = c.darker ((4.0f - edge) * 0.18f);
                c = c.darker (0.1f * std::abs (y / H - 0.5f));
            }
            else if (y < 70.0f)
            {
                // --- brushed aluminium: horizontal streaks, a soft anisotropic highlight band
                float lum = 0.93f - 0.15f * (y / 70.0f);
                lum += (valueNoise (x * 0.012f, y * 2.6f) - 0.5f) * 0.07f;
                lum += (valueNoise (x * 0.08f, y * 9.0f) - 0.5f) * 0.05f;
                lum += 0.09f * std::exp (-std::pow ((y - 24.0f) / 10.0f, 2.0f)) * (0.75f + 0.25f * valueNoise (x * 0.004f, 3.0f));
                lum += (hash2 (px, py) - 0.5f) * 0.025f;
                if (y > 66.0f) lum -= (y - 66.0f) * 0.06f;                                               // bevel
                if (y < 2.0f)  lum += (2.0f - y) * 0.05f;
                lum = juce::jlimit (0.0f, 1.0f, lum);
                // brushed brass: warm but kept light
                c = juce::Colour::fromFloatRGBA (juce::jmin (1.0f, lum * 1.04f), lum * 0.87f, lum * 0.60f, 1.0f);
            }
            else
            {
                // --- aged cream aluminium, like the pin board's plate: satin grain along x, soft mottling,
                //     a little darker toward the bottom and the edges
                const float t = (y - 70.0f) / (H - 70.0f);
                juce::Colour base = blendColour (juce::Colour (0xffd2ccba), juce::Colour (0xffb5ae99), t);
                const float grain = (valueNoise (x * 0.004f, y * 2.7f) - 0.5f) * 0.07f + (valueNoise (x * 0.03f, y * 7.0f) - 0.5f) * 0.03f;
                const float mott = (fbm (x * 0.008f, y * 0.008f, 3) - 0.5f) * 0.08f;
                const float tooth = (hash2 (px, py) - 0.5f) * 0.03f;
                const float vx = (x - W * 0.5f) / (W * 0.5f), vy = (y - H * 0.55f) / (H * 0.6f);
                const float vig = 1.0f - 0.10f * juce::jmin (1.0f, vx * vx * 0.6f + vy * vy);
                c = base.withMultipliedBrightness (juce::jmax (0.2f, (1.0f + grain + mott + tooth) * vig));
            }
            data.setPixelColour (px, py, c);
        }
    }
}

//==============================================================================
void drawKnobBase (juce::Graphics& g, juce::Rectangle<float> sq)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const float rs = S * 0.34f, rc = rs * 0.62f;

    // soft contact shadow + cast shadow (light from top left)
    for (int i = 6; i >= 1; --i)
    {
        const float k = (float) i / 6.0f;
        g.setColour (juce::Colours::black.withAlpha (0.10f * (1.0f - k) + 0.02f));
        g.fillEllipse (juce::Rectangle<float> (rs * (2.0f + 0.55f * k), rs * (2.0f + 0.55f * k)).withCentre (c.translated (S * 0.025f * k, S * 0.05f * k)));
    }

    // knurled skirt: each ridge catches the light differently around the circle
    g.setColour (juce::Colour (0xff121110));
    g.fillEllipse (juce::Rectangle<float> (rs * 2.0f, rs * 2.0f).withCentre (c));
    constexpr int ridges = 96;
    for (int i = 0; i < ridges; ++i)
    {
        const float a = (float) i / (float) ridges * juce::MathConstants<float>::twoPi;
        const float L = 0.5f + 0.5f * std::cos (a - lightAngle);
        const auto ridge = blendColour (juce::Colour (0xff141312), juce::Colour (0xff6e6a63), L * L);
        g.setColour (ridge);
        g.drawLine ({ polar (c, rs * 0.80f, a), polar (c, rs * 0.985f, a) }, juce::jmax (0.8f, S * 0.011f));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        const float a2 = a + juce::MathConstants<float>::pi / (float) ridges;
        g.drawLine ({ polar (c, rs * 0.80f, a2), polar (c, rs * 0.985f, a2) }, juce::jmax (0.5f, S * 0.006f));
    }
    // skirt shoulder: dark anodised ring with a top-left highlight
    juce::ColourGradient shoulder (juce::Colour (0xff3a3733), c.x - rs, c.y - rs, juce::Colour (0xff070706), c.x + rs * 0.7f, c.y + rs * 0.7f, false);
    g.setGradientFill (shoulder);
    g.fillEllipse (juce::Rectangle<float> (rs * 1.6f, rs * 1.6f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    juce::Path rim;
    rim.addCentredArc (c.x, c.y, rs * 0.8f, rs * 0.8f, 0.0f, lightAngle - 1.2f, lightAngle + 1.2f, true);
    g.strokePath (rim, juce::PathStrokeType (juce::jmax (0.8f, S * 0.012f)));

    // machined aluminium cap: spun finish (conic highlights) + fine rings + chamfer
    constexpr int wedges = 144;
    for (int i = 0; i < wedges; ++i)
    {
        const float a0 = (float) i / (float) wedges * juce::MathConstants<float>::twoPi;
        const float a1 = (float) (i + 1) / (float) wedges * juce::MathConstants<float>::twoPi + 0.01f;
        const float mid = 0.5f * (a0 + a1);
        float lum = 0.60f + 0.20f * std::cos (2.0f * (mid - lightAngle)) + 0.08f * std::cos (mid - lightAngle);
        lum += (hash2 (i, 7) - 0.5f) * 0.05f;
        juce::Path wedge;
        wedge.addPieSegment (juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c), a0, a1, 0.0f);
        g.setColour (juce::Colour::fromFloatRGBA (lum, lum * 0.99f, lum * 0.96f, 1.0f));
        g.fillPath (wedge);
    }
    for (int k = 1; k <= 16; ++k)
    {
        const float rr = rc * (float) k / 16.5f;
        g.setColour ((k % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.035f));
        g.drawEllipse (juce::Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (c), 0.6f);
    }
    juce::ColourGradient chamfer (juce::Colours::white.withAlpha (0.75f), c.x - rc, c.y - rc,
                                  juce::Colours::black.withAlpha (0.6f), c.x + rc, c.y + rc, false);
    g.setGradientFill (chamfer);
    juce::Path edge;
    edge.addEllipse (juce::Rectangle<float> (rc * 2.0f, rc * 2.0f).withCentre (c));
    g.strokePath (edge, juce::PathStrokeType (juce::jmax (1.0f, S * 0.016f)));
    juce::ColourGradient spec (juce::Colours::white.withAlpha (0.45f), c.x - rc * 0.4f, c.y - rc * 0.5f,
                               juce::Colours::white.withAlpha (0.0f), c.x - rc * 0.4f + rc * 0.45f, c.y - rc * 0.5f, true);
    g.setGradientFill (spec);
    g.fillEllipse (juce::Rectangle<float> (rc * 0.9f, rc * 0.9f).withCentre (c.translated (-rc * 0.4f, -rc * 0.5f)));
}

void drawKnobPointer (juce::Graphics& g, juce::Rectangle<float> sq, float pos)
{
    const float S = sq.getWidth();
    const auto c = sq.getCentre();
    const float rs = S * 0.34f, rc = rs * 0.62f;
    const float a = startAngle + juce::jlimit (0.0f, 1.0f, pos) * (endAngle - startAngle);

    // cream index line on the skirt
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawLine ({ polar (c, rc * 1.12f, a).translated (0.0f, 0.8f), polar (c, rs * 0.95f, a).translated (0.0f, 0.8f) }, juce::jmax (2.0f, S * 0.03f));
    g.setColour (Col::legend);
    g.drawLine ({ polar (c, rc * 1.12f, a), polar (c, rs * 0.95f, a) }, juce::jmax (2.0f, S * 0.03f));
    // engraved groove on the cap (dark cut with a lit lower lip)
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawLine ({ polar (c, rc * 0.2f, a).translated (0.5f, 0.7f), polar (c, rc * 0.88f, a).translated (0.5f, 0.7f) }, 1.0f);
    g.setColour (juce::Colour (0xff1c1b19));
    g.drawLine ({ polar (c, rc * 0.2f, a), polar (c, rc * 0.88f, a) }, juce::jmax (1.4f, S * 0.02f));
}

namespace
{
const juce::Colour lcdInk (0xff1e261c);

// seven-segment digit: bit 0..6 = a b c d e f g
int segmentsFor (juce::juce_wchar c)
{
    switch (c)
    {
        case '0': return 0x3f; case '1': return 0x06; case '2': return 0x5b; case '3': return 0x4f;
        case '4': return 0x66; case '5': return 0x6d; case '6': return 0x7d; case '7': return 0x07;
        case '8': return 0x7f; case '9': return 0x6f; case '-': return 0x40;
        default: return 0;
    }
}

void drawDigit (juce::Graphics& g, juce::Rectangle<float> cell, int segs, bool dot, bool plus)
{
    const float w = cell.getWidth(), h = cell.getHeight(), t = juce::jmax (1.2f, w * 0.19f), gap = t * 0.18f;
    const float x0 = cell.getX(), y0 = cell.getY(), ym = y0 + h * 0.5f;
    auto hSeg = [&] (float y)
    {
        juce::Path p;
        p.startNewSubPath (x0 + gap + t * 0.5f, y);
        p.lineTo (x0 + gap + t, y - t * 0.5f); p.lineTo (x0 + w - gap - t, y - t * 0.5f);
        p.lineTo (x0 + w - gap - t * 0.5f, y); p.lineTo (x0 + w - gap - t, y + t * 0.5f);
        p.lineTo (x0 + gap + t, y + t * 0.5f); p.closeSubPath();
        return p;
    };
    auto vSeg = [&] (float x, float ya, float yb)
    {
        juce::Path p;
        p.startNewSubPath (x, ya + gap + t * 0.5f);
        p.lineTo (x + t * 0.5f, ya + gap + t); p.lineTo (x + t * 0.5f, yb - gap - t);
        p.lineTo (x, yb - gap - t * 0.5f); p.lineTo (x - t * 0.5f, yb - gap - t);
        p.lineTo (x - t * 0.5f, ya + gap + t); p.closeSubPath();
        return p;
    };
    const juce::Path seg[7] {
        hSeg (y0 + t * 0.5f), vSeg (x0 + w - t * 0.5f, y0, ym), vSeg (x0 + w - t * 0.5f, ym, y0 + h),
        hSeg (y0 + h - t * 0.5f), vSeg (x0 + t * 0.5f, ym, y0 + h), vSeg (x0 + t * 0.5f, y0, ym), hSeg (ym) };
    const auto slant = juce::AffineTransform::shear (-0.1f, 0.0f).translated (0.1f * ym, 0.0f);   // the classic lean
    for (int k = 0; k < 7; ++k)
    {
        g.setColour (lcdInk.withAlpha ((segs >> k) & 1 ? 0.88f : 0.055f));   // unlit segments still faintly show
        g.fillPath (seg[k], slant);
    }
    if (plus)
    {
        g.setColour (lcdInk.withAlpha (0.88f));
        g.fillPath (vSeg (x0 + w * 0.5f, y0 + h * 0.22f, y0 + h * 0.78f), slant);
    }
    g.setColour (lcdInk.withAlpha (dot ? 0.88f : 0.055f));
    g.fillRect (x0 + w + t * 0.15f, y0 + h - t, t, t);
}

// right-aligned in 'cells' character cells; '.' rides on the previous digit
void drawSegText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, int cells, float digitH)
{
    struct Ch { int segs; bool dot; bool plus; };
    std::vector<Ch> chars;
    for (auto c : text)
    {
        if (c == '.' && ! chars.empty()) { chars.back().dot = true; continue; }
        chars.push_back ({ segmentsFor (c), false, c == '+' });
        if (c == '+') chars.back().segs = 0x40;
    }
    while ((int) chars.size() < cells) chars.insert (chars.begin(), { 0, false, false });
    const float dw = digitH * 0.52f, pitch = dw + digitH * 0.2f;
    float x = area.getRight() - pitch * (float) cells;
    const float y = area.getCentreY() - digitH * 0.5f;
    for (int i = (int) chars.size() - cells; i < (int) chars.size(); ++i, x += pitch)
        drawDigit (g, { x, y, dw, digitH }, chars[(size_t) i].segs, chars[(size_t) i].dot, chars[(size_t) i].plus);
}

void printed (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (heavyFont (size).withExtraKerningFactor (0.18f));
    g.setColour (c);
    g.drawText (t, r, j, false);
}

} // namespace

void drawRubberButton (juce::Graphics& g, juce::Rectangle<float> r, bool down, const juce::String& text)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.expanded (1.5f).translated (0.0f, 1.0f), 5.0f);
    const auto cap = r.translated (0.0f, down ? 1.0f : 0.0f);
    juce::ColourGradient cg (juce::Colour (down ? 0xff4a4d52 : 0xff5d6168), 0.0f, cap.getY(), juce::Colour (0xff2e3034), 0.0f, cap.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (cap, 4.5f);
    // soft moulded sheen fading down the cap, and a fine bright top edge
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (down ? 0.05f : 0.13f), 0.0f, cap.getY(),
                                juce::Colours::white.withAlpha (0.0f), 0.0f, cap.getY() + cap.getHeight() * 0.6f, false);
    g.setGradientFill (sheen);
    g.fillRoundedRectangle (cap.reduced (1.0f), 4.0f);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.08f : 0.2f));
    g.drawLine (cap.getX() + 5.0f, cap.getY() + 0.8f, cap.getRight() - 5.0f, cap.getY() + 0.8f, 0.7f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (cap, 4.5f, 0.6f);
    // the legend moulded into the key: tight lettering, truly centred, with a dark lip under it
    const auto f = heavyFont (9.0f).withExtraKerningFactor (0.06f);
    g.setFont (f);
    const auto tr = cap.translated (0.0f, -0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (text, tr.translated (0.0f, 1.0f), juce::Justification::centred, false);
    g.setColour (juce::Colour (0xffece8dc));
    g.drawText (text, tr, juce::Justification::centred, false);
}

void drawSectionFrame (juce::Graphics& g, const SectionLayout& s)
{
    const auto tf = heavyFont (11.0f).withExtraKerningFactor (0.18f);
    const float tw = textWidth (tf, s.title);
    const juce::Rectangle<float> tr (s.box.getX() + 12.0f, s.box.getY() - 7.0f, tw + 12.0f, 14.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.excludeClipRegion (tr.toNearestInt());
        g.setColour (Col::ink.withAlpha (0.55f));
        g.drawRoundedRectangle (s.box, 7.0f, 1.2f);
    }
    engraveText (g, s.title, tr, tf, Col::ink);

    for (const auto& ctl : s.controls)
    {
        engraveText (g, ctl.label, ctl.labelArea, labelFont (9.5f).withExtraKerningFactor (0.14f), Col::ink);
        if (ctl.kind == Kind::Knob)
            drawKnobScale (g, ctl.widget);
        else if (ctl.kind == Kind::Stepped)
        {
            // click-stop positions with their names round the knob
            if (const auto* names = stepNames (ctl.param))
            {
                const int n = names->size();
                const auto c = ctl.widget.getCentre();
                const float S = ctl.widget.getWidth();
                g.setFont (heavyFont (7.5f).withExtraKerningFactor (0.12f));
                for (int k = 0; k < n; ++k)
                {
                    const float a = startAngle + (endAngle - startAngle) * (float) k / (float) (n - 1);
                    g.setColour (Col::ink.withAlpha (0.8f));
                    g.drawLine ({ polar (c, S * 0.40f, a), polar (c, S * 0.47f, a) }, 1.3f);
                    // names sit outside the knob; on the sides they hang outwards so they never cover it
                    const auto p = polar (c, S * 0.47f + 9.0f, a);
                    const float sx = std::sin (a);
                    juce::Rectangle<float> r (60.0f, 10.0f);
                    auto just = juce::Justification::centred;
                    if (sx < -0.3f)      { r = r.withPosition (p.x - 62.0f, p.y - 5.0f); just = juce::Justification::centredRight; }
                    else if (sx > 0.3f)  { r = r.withPosition (p.x + 2.0f, p.y - 5.0f);  just = juce::Justification::centredLeft; }
                    else                 { r = r.withCentre (p.translated (0.0f, std::cos (a) > 0.0f ? -4.0f : 4.0f)); }
                    g.setColour (Col::inkDim);
                    g.drawText ((*names)[k], r, just, false);
                }
            }
        }
        else if (ctl.kind == Kind::Toggle)
        {
            const float side = juce::jmin (ctl.widget.getWidth(), ctl.widget.getHeight());
            const auto cc = ctl.widget.getCentre();
            g.setFont (heavyFont (7.5f).withExtraKerningFactor (0.2f));
            g.setColour (Col::inkDim);
            // a two-way switch names its positions (up = the second), otherwise ON / OFF
            const auto* names = stepNames (ctl.param);
            const juce::String up = names != nullptr ? (*names)[1] : juce::String ("ON");
            const juce::String down = names != nullptr ? (*names)[0] : juce::String ("OFF");
            g.drawText (up, juce::Rectangle<float> (70.0f, 10.0f).withCentre (cc.translated (0.0f, -side * 0.5f - 3.0f)), juce::Justification::centred, false);
            g.drawText (down, juce::Rectangle<float> (70.0f, 10.0f).withCentre (cc.translated (0.0f, side * 0.5f + 3.0f)), juce::Justification::centred, false);
        }
    }
}


//==============================================================================
namespace
{
const juce::Colour brassInk (0xff23170c);

void engravedOnBrass (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f, float alpha,
                      juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f);
    g.setColour (juce::Colour (0xfffff1d2).withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.0f), j, false);
    g.setColour (brassInk.withAlpha (alpha));
    g.drawText (t, r, j, false);
}
}

void drawLcdGlass (juce::Graphics& g, juce::Rectangle<float> d, bool lit)
{
    g.setColour (juce::Colour (0xff141210));
    g.fillRoundedRectangle (d.expanded (4.0f), 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawRoundedRectangle (d.expanded (4.5f).translated (0.0f, 0.8f), 5.0f, 0.8f);
    juce::ColourGradient lcd (lit ? juce::Colour (0xffc6cdb4) : juce::Colour (0xff8f977f), d.getX(), d.getY(),
                              lit ? juce::Colour (0xffa9b396) : juce::Colour (0xff7a826a), d.getRight(), d.getBottom(), false);
    g.setGradientFill (lcd);
    g.fillRoundedRectangle (d, 2.0f);
    juce::ColourGradient inner (juce::Colours::black.withAlpha (0.25f), 0.0f, d.getY(), juce::Colours::transparentBlack, 0.0f, d.getY() + 7.0f, false);
    g.setGradientFill (inner);
    g.fillRect (d.withHeight (7.0f));
}

void drawLcdNumber (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& digits, int cells, float digitH, float alpha)
{
    if (alpha < 0.99f) g.beginTransparencyLayer (alpha);
    drawSegText (g, digits, area, cells, digitH);
    if (alpha < 0.99f) g.endTransparencyLayer();
}

void drawLcdText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, juce::Justification j, float alpha)
{
    printed (g, t, r, size, lcdInk.withAlpha (alpha), j);
}

namespace
{
const juce::Colour printInk (0xff25221e);              // old black screen-print ink, slightly brown
const juce::Colour plateTone (0xffc6c0ae);             // the aged aluminium, for rubbed-through print
const juce::Colour keyColour[3] { juce::Colour (0xff3a3631), juce::Colour (0xffa9301f), juce::Colour (0xffe2d3ae) };   // OFF charcoal, ACCENT faded red, BEAT nicotine ivory

void printText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, const juce::Font& f,
                juce::Justification j = juce::Justification::centred, juce::Colour c = printInk)
{
    g.setFont (f);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

// worn screen print: specks and short scuffs of bare metal showing through the ink
void rubPrint (juce::Graphics& g, juce::Rectangle<float> area, int salt)
{
    const int n = (int) (area.getWidth() * area.getHeight() * 0.035f);
    for (int i = 0; i < n; ++i)
    {
        const float x = area.getX() + hash2 (i, 800 + salt) * area.getWidth(), y = area.getY() + hash2 (i, 900 + salt) * area.getHeight();
        g.setColour (plateTone.withAlpha (0.55f + 0.4f * hash2 (i, 1000 + salt)));
        if (hash2 (i, 1100 + salt) > 0.85f)
            g.drawLine (x, y, x + 2.0f + 5.0f * hash2 (i, 1200 + salt), y + (hash2 (i, 1300 + salt) - 0.5f) * 1.5f, 0.6f);
        else
        {
            const float d = 0.5f + 0.8f * hash2 (i, 1400 + salt);
            g.fillEllipse (x, y, d, d);
        }
    }
}

// a chunky old plastic key, seen from just above: a darker skirt, a matte cap, scuffs and grime
void drawKey (juce::Graphics& g, juce::Rectangle<float> r, int state, bool down, bool hover, int seed, bool mark = true)
{
    auto c = keyColour[juce::jlimit (0, 2, state)];
    const float age = hash2 (seed, 3);
    c = c.interpolatedWith (juce::Colour (0xffb9a27a), 0.06f + 0.08f * age);
    const float depth = down ? 2.0f : 4.5f, rad = juce::jmin (5.0f, r.getHeight() * 0.18f);
    auto cap = r.withTrimmedBottom (depth).translated (0.0f, down ? 2.5f : 0.0f);

    g.setColour (juce::Colours::black.withAlpha (0.55f));                       // the well it sits in
    g.fillRoundedRectangle (r.expanded (2.0f, 1.5f).translated (0.0f, 1.0f), rad + 1.5f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));                       // soft shadow on the plate
    g.fillRoundedRectangle (r.translated (1.5f, 3.0f), rad);
    g.setColour (c.darker (0.75f));                                             // skirt
    g.fillRoundedRectangle (cap.withBottom (r.getBottom()), rad);
    juce::ColourGradient face (c.brighter (hover ? 0.22f : 0.12f), cap.getX(), cap.getY(), c.darker (0.22f), cap.getX(), cap.getBottom(), false);
    g.setGradientFill (face);
    juce::Path capPath; capPath.addRoundedRectangle (cap, rad);
    g.fillPath (capPath);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (capPath);
        juce::ColourGradient fade (juce::Colour (0xffe9e2cf).withAlpha (0.12f + 0.1f * age), cap.getX() + cap.getWidth() * hash2 (seed, 5), cap.getY(),
                                   juce::Colour (0x00e9e2cf), cap.getRight(), cap.getBottom(), true);
        g.setGradientFill (fade);
        g.fillRect (cap);
        juce::ColourGradient dish (juce::Colours::black.withAlpha (0.0f), cap.getCentreX(), cap.getCentreY(),     // a shallow dish to press
                                   juce::Colours::black.withAlpha (0.16f), cap.getX(), cap.getCentreY(), true);
        g.setGradientFill (dish);
        g.fillRect (cap.reduced (3.0f));
        for (int i = 0; i < 9; ++i)
        {
            const float x = cap.getX() + cap.getWidth() * hash2 (seed, 10 + i), y = cap.getY() + cap.getHeight() * hash2 (seed, 20 + i);
            const float ang = hash2 (seed, 30 + i) * 3.14159f, len = 2.0f + 7.0f * hash2 (seed, 40 + i);
            g.setColour ((i % 3 == 0 ? juce::Colours::black : juce::Colour (0xfff3ecdc)).withAlpha (0.12f + 0.12f * hash2 (seed, 50 + i)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.45f);
        }
        juce::ColourGradient grime (juce::Colour (0x003a2c18), 0.0f, cap.getCentreY(), juce::Colour (0x553a2c18), 0.0f, cap.getBottom(), false);
        g.setGradientFill (grime);
        g.fillRect (cap);
    }
    g.setColour (juce::Colours::white.withAlpha (state == 0 ? 0.1f : 0.28f));   // worn top edge catching the light
    g.drawLine (cap.getX() + rad, cap.getY() + 0.8f, cap.getRight() - rad, cap.getY() + 0.8f, 0.9f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (cap.withBottom (r.getBottom()), rad, 0.7f);
    if (state == 1 && mark)   // an accent mark moulded into the accent key
    {
        const auto m = juce::Rectangle<float> (juce::jmin (12.0f, cap.getWidth() * 0.3f), juce::jmin (8.0f, cap.getHeight() * 0.3f)).withCentre (cap.getCentre());
        juce::Path acc;
        acc.startNewSubPath (m.getX(), m.getY()); acc.lineTo (m.getRight(), m.getCentreY()); acc.lineTo (m.getX(), m.getBottom());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (acc, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt), juce::AffineTransform::translation (0.0f, 0.7f));
        g.setColour (juce::Colour (0xffe9c9b4).withAlpha (0.55f));
        g.strokePath (acc, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
}

//==============================================================================
// The Putney's printed pin board: aged aluminium round a glossy black-navy board
const juce::Colour lineWhite (0xffe4dac2);             // yellowed white lines on the board
const juce::Colour pinColour[4] { juce::Colour (0), juce::Colour (0xffe2d3ae), juce::Colour (0xffa9301f), juce::Colour (0xff2f7d66) };   // -, ivory, red, green

void triangle (juce::Graphics& g, juce::Point<float> tip, float size, bool pointsRight)
{
    juce::Path p;
    if (pointsRight) p.addTriangle (tip.x - size, tip.y - size * 0.6f, tip.x - size, tip.y + size * 0.6f, tip.x, tip.y);
    else             p.addTriangle (tip.x - size * 0.6f, tip.y - size, tip.x + size * 0.6f, tip.y - size, tip.x, tip.y);
    g.setColour (printInk);
    g.fillPath (p);
}

// a chunky old plastic patch pin: matte, sun-faded, scuffed, a little chipped and grubby
void drawPin (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float glow)
{
    const auto cc = r.getCentre();
    const float R = r.getWidth() * 0.5f;
    const int seed = (int) (cc.x * 7.0f) * 131 + (int) (cc.y * 5.0f);
    const float age = hash2 (seed, 1);                                          // every pin has aged differently
    c = c.interpolatedWith (juce::Colour (0xffb9a27a), 0.10f + 0.12f * age).withMultipliedSaturation (0.92f - 0.12f * age);
    if (glow > 0.01f)
    {
        juce::ColourGradient halo (c.withAlpha (0.4f * glow), cc.x, cc.y, c.withAlpha (0.0f), cc.x + R * 2.2f, cc.y, true);
        g.setGradientFill (halo);
        g.fillEllipse (r.expanded (R * 1.3f));
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));                        // shadow on the board
    g.fillEllipse (r.translated (R * 0.2f, R * 0.38f).expanded (R * 0.1f));
    g.setColour (c.darker (0.7f));                                              // the side of the pin
    g.fillEllipse (r.translated (0.0f, R * 0.22f));

    const auto cap = r.reduced (R * 0.05f);
    juce::ColourGradient dome (c.brighter (0.12f + 0.45f * glow), cap.getX() + cap.getWidth() * 0.35f, cap.getY() + cap.getHeight() * 0.3f,
                               c.darker (0.28f), cap.getRight(), cap.getBottom(), true);
    g.setGradientFill (dome);
    g.fillEllipse (cap);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addEllipse (cap);
        g.reduceClipRegion (clip);
        // uneven fading: a paler, chalky patch where the light has hit it for decades
        const juce::Point<float> f { cap.getX() + cap.getWidth() * (0.25f + 0.4f * hash2 (seed, 2)), cap.getY() + cap.getHeight() * (0.2f + 0.35f * hash2 (seed, 3)) };
        juce::ColourGradient fade (juce::Colour (0xffe9e2cf).withAlpha (0.10f + 0.12f * age), f.x, f.y, juce::Colour (0x00e9e2cf), f.x + R * 1.1f, f.y, true);
        g.setGradientFill (fade);
        g.fillEllipse (cap);
        // grime settled round the lower edge
        juce::ColourGradient grime (juce::Colour (0x003a2c18), cc.x, cc.y - R * 0.1f, juce::Colour (0xff3a2c18).withAlpha (0.35f), cc.x, cap.getBottom(), false);
        g.setGradientFill (grime);
        g.fillEllipse (cap);
        // scuffs and tiny scratches across the cap
        for (int i = 0; i < 7; ++i)
        {
            const float x = cap.getX() + cap.getWidth() * hash2 (seed, 10 + i), y = cap.getY() + cap.getHeight() * hash2 (seed, 20 + i);
            const float ang = hash2 (seed, 30 + i) * 3.14159f, len = R * (0.25f + 0.5f * hash2 (seed, 40 + i));
            g.setColour ((i % 3 == 0 ? juce::Colours::black : juce::Colour (0xfff3ecdc)).withAlpha (0.18f + 0.12f * hash2 (seed, 50 + i)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.45f);
        }
        for (int i = 0; i < 10; ++i)                                            // pitting
        {
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            g.fillEllipse (juce::Rectangle<float> (0.7f, 0.7f).withCentre ({ cap.getX() + cap.getWidth() * hash2 (seed, 60 + i), cap.getY() + cap.getHeight() * hash2 (seed, 70 + i) }));
        }
    }
    // a soft, worn sheen instead of a glossy spot
    g.setColour (juce::Colours::white.withAlpha (0.16f + 0.1f * glow));
    g.fillEllipse (juce::Rectangle<float> (cap.getWidth() * 0.42f, cap.getHeight() * 0.26f)
                       .withCentre ({ cap.getX() + cap.getWidth() * 0.4f, cap.getY() + cap.getHeight() * 0.32f }));
    if (age > 0.55f)                                                            // a chip out of the rim
    {
        const float ang = hash2 (seed, 80) * 6.283f;
        const juce::Point<float> ch { cc.x + std::cos (ang) * R * 0.86f, cc.y + std::sin (ang) * R * 0.86f };
        g.setColour (c.darker (0.8f).withAlpha (0.8f));
        g.fillEllipse (juce::Rectangle<float> (R * 0.28f, R * 0.22f).withCentre (ch));
    }
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawEllipse (cap, 0.6f);
}

// an empty hole: a yellowed white ring round a black well, rubbed by years of pins
void drawSocket (juce::Graphics& g, juce::Rectangle<float> r, bool hover)
{
    const auto cc = r.getCentre();
    const int seed = (int) (cc.x * 7.0f) * 131 + (int) (cc.y * 5.0f);
    const float wear = hash2 (seed, 90);
    if (wear > 0.35f)                                                           // a dull scuffed halo on the board
    {
        juce::ColourGradient rub (juce::Colour (0xff8c8a80).withAlpha (0.10f + 0.12f * wear), cc.x, cc.y,
                                  juce::Colour (0x008c8a80), cc.x + r.getWidth() * 0.6f, cc.y, true);
        g.setGradientFill (rub);
        g.fillEllipse (r.expanded (2.0f));
    }
    const auto h = juce::Rectangle<float> (9.0f, 9.0f).withCentre (cc);
    g.setColour (juce::Colours::black);
    g.fillEllipse (h);
    g.setColour (lineWhite.withAlpha (0.62f + 0.2f * hash2 (seed, 91)));
    g.drawEllipse (h, 1.1f);
    if (wear > 0.6f)                                                            // the ring rubbed thin on one side
    {
        juce::Path arc;
        const float a0 = hash2 (seed, 92) * 6.283f;
        arc.addCentredArc (cc.x, cc.y, 4.5f, 4.5f, 0.0f, a0, a0 + 1.6f, true);
        g.setColour (juce::Colour (0xff0a0c12).withAlpha (0.7f));
        g.strokePath (arc, juce::PathStrokeType (1.3f));
    }
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillEllipse (h.reduced (2.6f).translated (0.6f, 0.8f));
    if (hover)
    {
        g.setColour (lineWhite.withAlpha (0.7f));
        g.drawEllipse (r.reduced (1.0f), 1.0f);
    }
}


// a lifetime of wear over the whole cream face: oxidation, scratches, dust, grime at the edges
void drawFaceWear (juce::Graphics& g, juce::Rectangle<float> p)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (p.toNearestInt());
    const float area = p.getWidth() * p.getHeight() / (554.0f * 538.0f);
    const int blots = (int) (70 * area), scratches = (int) (220 * area), dust = (int) (500 * area);
    for (int i = 0; i < blots; ++i)
    {
        const juce::Point<float> c { p.getX() + hash2 (i, 1301) * p.getWidth(), p.getY() + hash2 (i, 1303) * p.getHeight() };
        const float rr = 10.0f + 60.0f * hash2 (i, 1305) * hash2 (i, 1306);
        const bool dark = hash2 (i, 1307) > 0.35f;
        const juce::Colour tone = dark ? juce::Colour (0xff6b5f44) : juce::Colour (0xffe8e2d0);
        juce::ColourGradient blot (tone.withAlpha ((dark ? 0.09f : 0.11f) + 0.07f * hash2 (i, 1309)), c.x, c.y, tone.withAlpha (0.0f), c.x + rr, c.y, true);
        g.setGradientFill (blot);
        g.fillEllipse (juce::Rectangle<float> (rr * 2.0f, rr * (1.0f + hash2 (i, 1311))).withCentre (c));
    }
    for (int i = 0; i < scratches; ++i)
    {
        const float x = p.getX() + hash2 (i, 1401) * p.getWidth(), y = p.getY() + hash2 (i, 1403) * p.getHeight();
        const float ang = (hash2 (i, 1405) - 0.5f) * (hash2 (i, 1406) > 0.8f ? 3.0f : 0.35f);
        const float len = 4.0f + 46.0f * hash2 (i, 1407) * hash2 (i, 1408);
        g.setColour ((hash2 (i, 1409) > 0.45f ? juce::Colour (0xfff6f2e6) : juce::Colour (0xff4a4235)).withAlpha (0.10f + 0.14f * hash2 (i, 1411)));
        g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.5f);
    }
    for (int i = 0; i < dust; ++i)
    {
        g.setColour (juce::Colour (0xff3d3427).withAlpha (0.08f + 0.18f * hash2 (i, 1501)));
        const float d = 0.5f + 1.1f * hash2 (i, 1503) * hash2 (i, 1504);
        g.fillEllipse (p.getX() + hash2 (i, 1505) * p.getWidth(), p.getY() + hash2 (i, 1507) * p.getHeight(), d, d);
    }
    const float e = 22.0f;
    juce::ColourGradient gt (juce::Colour (0x663a2f1d), 0.0f, p.getY(), juce::Colour (0x003a2f1d), 0.0f, p.getY() + e, false);
    g.setGradientFill (gt); g.fillRect (p.withHeight (e));
    juce::ColourGradient gb (juce::Colour (0x003a2f1d), 0.0f, p.getBottom() - e, juce::Colour (0x773a2f1d), 0.0f, p.getBottom(), false);
    g.setGradientFill (gb); g.fillRect (p.withTrimmedTop (p.getHeight() - e));
    juce::ColourGradient gl (juce::Colour (0x553a2f1d), p.getX(), 0.0f, juce::Colour (0x003a2f1d), p.getX() + e, 0.0f, false);
    g.setGradientFill (gl); g.fillRect (p.withWidth (e));
    juce::ColourGradient gr (juce::Colour (0x003a2f1d), p.getRight() - e, 0.0f, juce::Colour (0x553a2f1d), p.getRight(), 0.0f, false);
    g.setGradientFill (gr); g.fillRect (p.withTrimmedLeft (p.getWidth() - e));
}

void drawNavyBoard (juce::Graphics& g, juce::Rectangle<float> b)
{
    // the board: deep glossy black-navy with soft reflections
    g.setColour (juce::Colours::black);
    g.fillRect (b.expanded (1.5f));
    juce::ColourGradient navy (juce::Colour (0xff111725), b.getX(), b.getY(), juce::Colour (0xff07090f), b.getRight(), b.getBottom(), false);
    g.setGradientFill (navy);
    g.fillRect (b);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (b.toNearestInt());
        for (int i = 0; i < 9; ++i)   // mottled reflections
        {
            const juce::Point<float> c { b.getX() + hash2 (i, 211) * b.getWidth(), b.getY() + hash2 (i, 223) * b.getHeight() };
            const float r = 60.0f + 120.0f * hash2 (i, 227);
            juce::ColourGradient sheen (juce::Colour (0xff3a4a66).withAlpha (0.08f + 0.08f * hash2 (i, 229)), c.x, c.y,
                                        juce::Colour (0xff2f4a7a).withAlpha (0.0f), c.x + r, c.y, true);
            g.setGradientFill (sheen);
            g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 0.9f).withCentre (c));
        }
        juce::ColourGradient top (juce::Colours::white.withAlpha (0.04f), 0.0f, b.getY(), juce::Colours::transparentWhite, 0.0f, b.getY() + b.getHeight() * 0.5f, false);
        g.setGradientFill (top);
        g.fillRect (b);
        for (int i = 0; i < 160; ++i)   // fine hairline scratches in the old lacquer
        {
            const float x = b.getX() + hash2 (i, 601) * b.getWidth(), y = b.getY() + hash2 (i, 603) * b.getHeight();
            const float ang = hash2 (i, 605) * 3.14159f, len = 3.0f + 26.0f * hash2 (i, 607) * hash2 (i, 608);
            g.setColour (juce::Colour (0xffb8b6ad).withAlpha (0.04f + 0.06f * hash2 (i, 609)));
            g.drawLine (x, y, x + std::cos (ang) * len, y + std::sin (ang) * len, 0.5f);
        }
        for (int i = 0; i < 400; ++i)   // dust
        {
            g.setColour (juce::Colour (0xff9a968a).withAlpha (0.08f + 0.14f * hash2 (i, 701)));
            const float d = 0.5f + 0.9f * hash2 (i, 703);
            g.fillEllipse (b.getX() + hash2 (i, 705) * b.getWidth(), b.getY() + hash2 (i, 707) * b.getHeight(), d, d);
        }
    }
}
} // namespace

//==============================================================================
// The Putney layout
const std::vector<SectionLayout>& sections()
{
    using namespace Params;
    using K = Kind;
    static const std::vector<SectionLayout> all {
        makeSection ("OSCILLATOR 1", -2, { 46.0f, 666.0f, 336.0f, 180.0f }, {
            { { osc1Freq, "FREQUENCY", K::Knob }, { osc1Shape, "SHAPE", K::Knob }, { osc1Sine, "SINE", K::Knob }, { osc1Saw, "SAW", K::Knob } } }),
        makeSection ("OSCILLATOR 2", -2, { 392.0f, 666.0f, 336.0f, 180.0f }, {
            { { osc2Freq, "FREQUENCY", K::Knob }, { osc2Shape, "SHAPE", K::Knob }, { osc2Square, "SQUARE", K::Knob }, { osc2Tri, "TRIANGLE", K::Knob } } }),
        makeSection ("OSCILLATOR 3", -2, { 738.0f, 666.0f, 336.0f, 180.0f }, {
            { { osc3Freq, "FREQUENCY", K::Knob }, { osc3Shape, "SHAPE", K::Knob }, { osc3Square, "SQUARE", K::Knob }, { osc3Tri, "TRIANGLE", K::Knob } } }),
        makeSection ("NOISE", -2, { 46.0f, 860.0f, 220.0f, 160.0f }, {
            { { noiseColour, "COLOUR", K::Knob }, { noiseLevel, "LEVEL", K::Knob } } }),
        makeSection ("RING MOD", -2, { 276.0f, 860.0f, 110.0f, 160.0f }, {
            { { ringLevel, "LEVEL", K::Knob } } }),
        makeSection ("FILTER", -2, { 396.0f, 860.0f, 330.0f, 160.0f }, {
            { { filterFreq, "FREQUENCY", K::Knob }, { filterResponse, "RESPONSE", K::Knob }, { filterLevel, "LEVEL", K::Knob } } }),
        makeSection ("REVERB", -2, { 736.0f, 860.0f, 338.0f, 160.0f }, {
            { { reverbMix, "MIX", K::Knob }, { reverbLevel, "LEVEL", K::Knob } } }),
        makeSectionIn ("ENVELOPE", -2, { 46.0f, 1034.0f, 560.0f, 160.0f }, { 52.0f, 1050.0f, 474.0f, 136.0f }, {
            { { envAttack, "ATTACK", K::Knob }, { envOn, "ON", K::Knob }, { envDecay, "DECAY", K::Knob },
              { envOff, "OFF", K::Knob }, { envTrapezoid, "TRAPEZOID", K::Knob }, { envSignal, "SIGNAL", K::Knob } } }),
        makeSection ("OUTPUT", -2, { 616.0f, 1034.0f, 458.0f, 160.0f }, {
            { { out1Level, "CH 1 LEVEL", K::Knob }, { out1Filter, "FILTER", K::Knob }, { out1Pan, "PAN", K::Knob },
              { out2Level, "CH 2 LEVEL", K::Knob }, { out2Filter, "FILTER", K::Knob }, { out2Pan, "PAN", K::Knob } } }),
        makeSectionIn ("SEQUENCER", -2, seqBox, { 54.0f, 1222.0f, 584.0f, 100.0f }, {
            { { seqRun, "RUN", K::Toggle }, { seqRate, "RATE", K::Selector }, { Params::seqSteps, "STEPS", K::Number }, { seqTrigger, "TRIGGERS ENV", K::Toggle } } }),
        makeSection ("VOICE", -2, { 656.0f, 1208.0f, 418.0f, 238.0f }, {
            { { voiceMode, "MODE", K::Toggle }, { master, "MASTER", K::Knob } },
            { { glide, "GLIDE", K::Knob }, { tune, "TUNE", K::Knob }, { drift, "DRIFT", K::Knob } } }),
        makeSectionIn ("JOYSTICK", -2, joystickBox, { 840.0f, 414.0f, 222.0f, 226.0f }, {
            { { joyXRange, "X RANGE", K::Knob }, { joyYRange, "Y RANGE", K::Knob } } }),
    };
    return all;
}

juce::Point<float> holeCentre (int src, int dst)
{
    return { gridX + ((float) dst + 0.5f) * pinPitch, gridY + ((float) src + 0.5f) * pinPitch };
}

juce::Rectangle<float> matrixBoard()
{
    return { gridX - 6.0f, gridY - 6.0f, pinPitch * 16.0f + 12.0f, pinPitch * 16.0f + 12.0f };
}

juce::Rectangle<float> stepKnob (int step)
{
    const float w = seqStepArea.getWidth() / 16.0f;
    return juce::Rectangle<float> (30.0f, 30.0f).withCentre ({ seqStepArea.getX() + w * ((float) step + 0.5f), seqStepArea.getY() + 19.0f });
}
juce::Point<float> stepLamp (int step) { return { stepKnob (step).getCentreX(), seqStepArea.getY() + 46.0f }; }
juce::Rectangle<float> stepKey (int step)
{
    return juce::Rectangle<float> (27.0f, 22.0f).withCentre ({ stepKnob (step).getCentreX(), seqStepArea.getY() + 70.0f });
}

namespace
{
void drawMatrixPrint (juce::Graphics& g)
{
    const auto p = matrixPlate;   // printed straight onto the panel
    const auto b = matrixBoard();
    drawNavyBoard (g, b);

    // white rules between every group of four, holes in every crossing
    for (int k = 4; k < 16; k += 4)
    {
        g.setColour (lineWhite.withAlpha (0.55f));
        g.fillRect (gridX + (float) k * pinPitch - 0.6f, b.getY() + 2.0f, 1.2f, b.getHeight() - 4.0f);
        g.fillRect (b.getX() + 2.0f, gridY + (float) k * pinPitch - 0.6f, b.getWidth() - 4.0f, 1.2f);
    }
    for (int s = 0; s < 16; ++s)
        for (int d = 0; d < 16; ++d)
            drawSocket (g, juce::Rectangle<float> (pinPitch - 4.0f, pinPitch - 4.0f).withCentre (holeCentre (s, d)), false);

    // sources: printed names in ruled boxes pointing into the board, index squares on the right
    const float lx0 = p.getX() + 12.0f, lx1 = b.getX() - 3.0f;
    g.setColour (printInk);
    g.drawRect (juce::Rectangle<float> (lx0, gridY, lx1 - lx0, pinPitch * 16.0f), 1.0f);
    for (int s = 0; s < 16; ++s)
    {
        const float y0 = gridY + (float) s * pinPitch;
        if (s > 0) { g.setColour (printInk.withAlpha (s % 4 == 0 ? 1.0f : 0.45f)); g.fillRect (lx0, y0 - 0.5f, lx1 - lx0, s % 4 == 0 ? 1.2f : 0.7f); }
        printText (g, Matrix::sourceNames[s], { lx0 + 6.0f, y0, lx1 - lx0 - 18.0f, pinPitch }, heavyFont (8.2f).withExtraKerningFactor (0.04f), juce::Justification::centredLeft);
        triangle (g, { lx1 - 1.0f, y0 + pinPitch * 0.5f }, 6.0f, true);
        const auto sq = juce::Rectangle<float> (15.0f, 15.0f).withCentre ({ b.getRight() + 13.0f, y0 + pinPitch * 0.5f });
        g.setColour (printInk);
        g.fillRect (sq);
        printText (g, juce::String (s + 1), sq, heavyFont (8.0f), juce::Justification::centred, juce::Colour (0xffd9d2be));
    }

    // destinations: names read upwards, lettered A-P, each pointing down into the board
    for (int d = 0; d < 16; ++d)
    {
        const float x = gridX + ((float) d + 0.5f) * pinPitch;
        const auto sq = juce::Rectangle<float> (15.0f, 14.0f).withCentre ({ x, b.getY() - 19.0f });
        g.setColour (printInk);
        g.fillRect (sq);
        printText (g, juce::String::charToString ((juce::juce_wchar) ('A' + d)), sq, heavyFont (8.0f), juce::Justification::centred, juce::Colour (0xffd9d2be));
        triangle (g, { x, b.getY() - 2.0f }, 5.0f, false);
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, x, sq.getY() - 4.0f));
        printText (g, Matrix::destNames[d], { x, sq.getY() - 4.0f - 5.5f, 96.0f, 11.0f }, heavyFont (8.2f).withExtraKerningFactor (0.04f), juce::Justification::centredLeft);
        if (d > 0)
        {
            g.setColour (printInk.withAlpha (d % 4 == 0 ? 1.0f : 0.45f));
            g.fillRect (x, sq.getY() - 4.0f + pinPitch * 0.5f - 0.35f, 70.0f, d % 4 == 0 ? 1.2f : 0.7f);
        }
    }

    // the corner: title and the pin legend
    const juce::Rectangle<float> corner (lx0, p.getY() + 12.0f, lx1 - lx0 + 2.0f, gridY - p.getY() - 46.0f);
    printText (g, "PINS", { corner.getX(), corner.getY() + 6.0f, corner.getWidth(), 12.0f }, heavyFont (9.0f).withExtraKerningFactor (0.2f), juce::Justification::centredLeft);
    const char* names[] { "IVORY", "RED", "GREEN" };
    const char* what[]  { "STANDARD", "PRECISE", "GENTLE" };
    for (int k = 0; k < 3; ++k)
    {
        const float y = corner.getY() + 30.0f + (float) k * 19.0f;
        drawPin (g, juce::Rectangle<float> (13.0f, 13.0f).withCentre ({ corner.getX() + 7.0f, y }), pinColour[k + 1], 0.0f);
        printText (g, names[k], { corner.getX() + 18.0f, y - 6.0f, 50.0f, 12.0f }, heavyFont (8.0f), juce::Justification::centredLeft);
        printText (g, what[k], { corner.getX() + 54.0f, y - 6.0f, 70.0f, 12.0f }, labelFont (7.2f).withExtraKerningFactor (0.08f), juce::Justification::centredLeft);
    }

    // how to use it
    printText (g, juce::String (juce::CharPointer_UTF8 ("CLICK A HOLE: PIN IN  \xc2\xb7  CLICK A PIN: NEXT COLOUR  \xc2\xb7  RIGHT-CLICK: PULL OUT")),
               { b.getX(), b.getBottom() + 6.0f, b.getWidth() + 26.0f, 11.0f }, labelFont (7.6f).withExtraKerningFactor (0.08f), juce::Justification::centred);
    rubPrint (g, { lx0 - 2.0f, gridY - 2.0f, lx1 - lx0 + 4.0f, pinPitch * 16.0f + 4.0f }, 3);
    rubPrint (g, { gridX - 4.0f, p.getY() + 6.0f, pinPitch * 16.0f + 8.0f, gridY - p.getY() - 30.0f }, 5);
    rubPrint (g, { b.getRight() + 3.0f, gridY, 22.0f, pinPitch * 16.0f }, 9);
}

void drawJoystickBase (juce::Graphics& g)
{
    const auto w = joystickWell;   // printed straight onto the panel
    const auto c = w.getCentre();
    // printed travel square and cross
    g.setColour (printInk.withAlpha (0.8f));
    g.drawRect (w.reduced (22.0f), 1.0f);
    g.fillRect (c.x - 0.5f, w.getY() + 16.0f, 1.0f, w.getHeight() - 32.0f);
    g.fillRect (w.getX() + 16.0f, c.y - 0.5f, w.getWidth() - 32.0f, 1.0f);
    triangle (g, { w.getRight() - 10.0f, c.y }, 6.0f, true);
    printText (g, "X", { w.getRight() - 20.0f, c.y + 4.0f, 12.0f, 10.0f }, heavyFont (8.0f));
    juce::Path up; up.addTriangle (c.x - 3.6f, w.getY() + 16.0f, c.x + 3.6f, w.getY() + 16.0f, c.x, w.getY() + 10.0f);
    g.setColour (printInk); g.fillPath (up);
    printText (g, "Y", { c.x + 4.0f, w.getY() + 8.0f, 12.0f, 10.0f }, heavyFont (8.0f));
    // the rubber gaiter
    const float rg = 34.0f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (rg * 2.2f, rg * 2.2f).withCentre (c.translated (1.5f, 3.0f)));
    for (int k = 5; k >= 0; --k)
    {
        const float r = rg * (0.35f + 0.13f * (float) k);
        juce::ColourGradient rub (juce::Colour (0xff2a2826), c.x - r * 0.5f, c.y - r * 0.6f, juce::Colour (0xff0c0b0a), c.x + r, c.y + r, true);
        g.setGradientFill (rub);
        g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c).reduced (0.8f), 0.8f);
    }
    rubPrint (g, w.reduced (6.0f), 21);
}

void drawScopeBezel (juce::Graphics& g)
{
    const auto s = scopeScreen;
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (s.expanded (10.0f).translated (0.0f, 2.0f), 12.0f);
    juce::ColourGradient bez (juce::Colour (0xff35322e), s.getX(), s.getY() - 10.0f, juce::Colour (0xff141311), s.getX(), s.getBottom() + 10.0f, false);
    g.setGradientFill (bez);
    g.fillRoundedRectangle (s.expanded (9.0f), 11.0f);
    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.drawRoundedRectangle (s.expanded (8.5f), 11.0f, 0.8f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (s.expanded (2.0f), 14.0f);
    for (auto pt : { s.getTopLeft().translated (-4.0f, -4.0f), s.getTopRight().translated (4.0f, -4.0f),
                     s.getBottomLeft().translated (-4.0f, 4.0f), s.getBottomRight().translated (4.0f, 4.0f) })
        drawScrew (g, pt, 2.6f, pt.x * 0.1f);
    engraveText (g, "VOLTS / TIME", { s.getX(), s.getBottom() + 12.0f, s.getWidth(), 12.0f }, labelFont (8.0f).withExtraKerningFactor (0.2f), Col::inkDim);
}
} // namespace

//==============================================================================
void drawBackground (juce::Graphics& g)
{
    // nameplate shadow and engraving (the brass itself comes from paintTextures)
    juce::ColourGradient hs (juce::Colours::black.withAlpha (0.5f), 0.0f, 70.0f, juce::Colours::transparentBlack, 0.0f, 82.0f, false);
    g.setGradientFill (hs);
    g.fillRect (34.0f, 70.0f, W - 68.0f, 12.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawHorizontalLine (70, 34.0f, W - 34.0f);

    const float x0 = 64.0f;
    const auto nameFont = wideFont (32.0f);
    const float nameW = textWidth (nameFont, "THE PUTNEY");
    engravedOnBrass (g, "THE PUTNEY", { x0, 7.0f, nameW + 20.0f, 38.0f }, nameFont, 1.0f);
    {
        const juce::String sub ("VOLTAGE CONTROLLED STUDIO");
        auto f = heavyFont (8.5f);
        const float plain = textWidth (f, sub);
        const float kern = (nameW - 4.0f - plain) / (8.5f * (float) sub.length());
        engravedOnBrass (g, sub, { x0 + 2.0f, 45.0f, nameW + 20.0f, 12.0f }, f.withExtraKerningFactor (kern), 0.85f);
    }
    const float divX = x0 + nameW + 14.0f;
    g.setColour (juce::Colour (0xfffff1d2).withAlpha (0.5f));
    g.fillRect (divX + 1.0f, 20.0f, 1.0f, 30.0f);
    g.setColour (brassInk.withAlpha (0.55f));
    g.fillRect (divX, 20.0f, 1.2f, 30.0f);
    if (signatureImage.isValid())
    {
        const float sh = 32.0f, sw = sh * (float) signatureImage.getWidth() / (float) signatureImage.getHeight();
        g.setColour (brassInk.withAlpha (0.78f));
        g.drawImage (signatureImage, juce::Rectangle<float> (divX + 14.0f, 35.0f - sh * 0.5f, sw, sh), juce::RectanglePlacement::stretchToFit, true);
    }
    engravedOnBrass (g, "PATCH CHART", { patchLcd.getX() - 96.0f, patchLcd.getY(), 88.0f, patchLcd.getHeight() },
                     heavyFont (8.5f).withExtraKerningFactor (0.2f), 0.85f, juce::Justification::centredRight);
    engravedOnBrass (g, "POWER", { powerLamp.x - 25.0f, 47.0f, 50.0f, 12.0f }, heavyFont (8.0f).withExtraKerningFactor (0.25f), 0.8f, juce::Justification::centred);
    drawScrew (g, { 48.0f, 35.0f }, 5.0f, 0.6f);
    drawScrew (g, { W - 48.0f, 35.0f }, 5.0f, 2.1f);
    drawLcdGlass (g, patchLcd, true);

    drawFaceWear (g, { 34.0f, 71.0f, W - 68.0f, H - 71.0f });
    for (const auto& sec : sections())
        drawSectionFrame (g, sec);
    drawSectionFrame (g, { "PATCH MATRIX", -2, matrixBox, {} });
    drawSectionFrame (g, { "OSCILLOSCOPE", -2, scopeBox, {} });

    drawMatrixPrint (g);
    drawJoystickBase (g);
    drawScopeBezel (g);

    // the envelope's TRIGGER button legend and its lamp ring
    engraveText (g, "TRIGGER", { envTrigger.getX() - 14.0f, envTrigger.getBottom() + 22.0f, envTrigger.getWidth() + 28.0f, 14.0f },
                 labelFont (9.5f).withExtraKerningFactor (0.14f), Col::ink);

    // sequencer steps: a scale round each little pitch knob, numbers under the keys
    for (int k = 0; k < 16; ++k)
    {
        const auto kn = stepKnob (k);
        const auto c = kn.getCentre();
        for (int t = 0; t <= 4; ++t)
        {
            const float a = startAngle + (endAngle - startAngle) * (float) t / 4.0f;
            g.setColour (Col::ink.withAlpha (t == 2 ? 0.9f : 0.5f));
            g.drawLine ({ polar (c, 16.5f, a), polar (c, t == 2 ? 20.0f : 19.0f, a) }, t == 2 ? 1.3f : 0.9f);
        }
        engraveText (g, juce::String (k + 1), { c.x - 12.0f, stepKey (k).getBottom() + 4.0f, 24.0f, 11.0f }, heavyFont (8.0f), Col::inkDim);
    }
}

//==============================================================================
void drawMatrix (juce::Graphics& g, const MatrixView& v)
{
    // hover: a soft band along the row and column, and the two names lit
    if (v.hoverSrc >= 0 && v.hoverDst >= 0)
    {
        const auto b = matrixBoard();
        const auto hc = holeCentre (v.hoverSrc, v.hoverDst);
        g.setColour (Col::amber.withAlpha (0.10f));
        g.fillRect (juce::Rectangle<float> (b.getX(), hc.y - pinPitch * 0.5f, hc.x - b.getX(), pinPitch));
        g.fillRect (juce::Rectangle<float> (hc.x - pinPitch * 0.5f, b.getY(), pinPitch, hc.y - b.getY()));
        const float lx0 = matrixPlate.getX() + 12.0f, lx1 = b.getX() - 3.0f;
        g.setColour (printInk);
        const juce::Rectangle<float> rowBox (lx0 + 1.0f, gridY + (float) v.hoverSrc * pinPitch + 1.0f, lx1 - lx0 - 14.0f, pinPitch - 2.0f);
        g.fillRect (rowBox);
        printText (g, Matrix::sourceNames[v.hoverSrc], rowBox.withTrimmedLeft (5.0f), heavyFont (8.2f).withExtraKerningFactor (0.04f), juce::Justification::centredLeft, juce::Colour (0xfff2d9a0));
        const float x = hc.x;
        const auto sq = juce::Rectangle<float> (15.0f, 14.0f).withCentre ({ x, b.getY() - 19.0f });
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, x, sq.getY() - 4.0f));
        const juce::Rectangle<float> colBox (x, sq.getY() - 4.0f - pinPitch * 0.5f + 1.0f, 98.0f, pinPitch - 2.0f);
        g.setColour (printInk);
        g.fillRect (colBox);
        printText (g, Matrix::destNames[v.hoverDst], colBox.withTrimmedLeft (2.0f), heavyFont (8.2f).withExtraKerningFactor (0.04f), juce::Justification::centredLeft, juce::Colour (0xfff2d9a0));
    }
    for (int s = 0; s < 16; ++s)
        for (int d = 0; d < 16; ++d)
        {
            const auto r = juce::Rectangle<float> (17.0f, 17.0f).withCentre (holeCentre (s, d));
            if (const int p = v.pins[s][d])
                drawPin (g, r, pinColour[juce::jlimit (1, 3, p)], 0.0f);
            else if (s == v.hoverSrc && d == v.hoverDst)
            {
                g.setColour (lineWhite.withAlpha (0.8f));
                g.drawEllipse (r.reduced (1.5f), 1.2f);
            }
        }
}

void drawJoystick (juce::Graphics& g, float x, float y, bool held)
{
    const auto c = joystickWell.getCentre();
    const float travel = 44.0f;
    const juce::Point<float> top { c.x + x * travel, c.y - y * travel };
    // shadow of the stick on the plate, the chrome shaft, the black ball
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawLine ({ c.translated (3.0f, 5.0f), top.translated (8.0f, 12.0f) }, 7.0f);
    g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (top.translated (8.0f, 12.0f)));
    juce::Path shaft;
    const auto dir = (top - c);
    const float len = juce::jmax (0.001f, dir.getDistanceFromOrigin());
    const juce::Point<float> nrm = len > 0.5f ? juce::Point<float> (-dir.y / len, dir.x / len) : juce::Point<float> (1.0f, 0.0f);
    shaft.startNewSubPath (c + nrm * 4.5f); shaft.lineTo (top + nrm * 3.5f); shaft.lineTo (top - nrm * 3.5f); shaft.lineTo (c - nrm * 4.5f); shaft.closeSubPath();
    juce::ColourGradient chrome (juce::Colour (0xff2a2824), c.x - 5.0f, c.y, juce::Colour (0xffd8d2c4), c.x + 1.0f, c.y, false);
    chrome.addColour (0.8, juce::Colour (0xff5a554c));
    g.setGradientFill (chrome);
    g.fillPath (shaft);
    g.setColour (juce::Colour (0xff111010));
    g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (c));   // the gaiter's mouth
    const float rb = 14.0f;
    const auto ball = juce::Rectangle<float> (rb * 2.0f, rb * 2.0f).withCentre (top);
    juce::ColourGradient bk (juce::Colour (held ? 0xff4a4642 : 0xff3a3734), top.x - rb * 0.4f, top.y - rb * 0.5f, juce::Colour (0xff050505), top.x + rb, top.y + rb, true);
    g.setGradientFill (bk);
    g.fillEllipse (ball);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.fillEllipse (juce::Rectangle<float> (rb * 0.6f, rb * 0.4f).withCentre (top.translated (-rb * 0.35f, -rb * 0.45f)));
    g.setColour (juce::Colours::black);
    g.drawEllipse (ball, 0.8f);
}

void drawScope (juce::Graphics& g, const float* samples, int count, bool live)
{
    const auto s = scopeScreen;
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip; clip.addRoundedRectangle (s, 14.0f);
    g.reduceClipRegion (clip);
    juce::ColourGradient glass (juce::Colour (0xff10241a), s.getCentreX(), s.getCentreY(), juce::Colour (0xff050c08), s.getX(), s.getY(), true);
    g.setGradientFill (glass);
    g.fillRect (s);
    // graticule
    g.setColour (juce::Colour (0xff4fd38a).withAlpha (0.13f));
    for (int k = 1; k < 10; ++k) g.fillRect (s.getX() + s.getWidth() * (float) k / 10.0f - 0.4f, s.getY(), 0.8f, s.getHeight());
    for (int k = 1; k < 8; ++k)  g.fillRect (s.getX(), s.getY() + s.getHeight() * (float) k / 8.0f - 0.4f, s.getWidth(), 0.8f);
    g.setColour (juce::Colour (0xff4fd38a).withAlpha (0.25f));
    g.fillRect (s.getX(), s.getCentreY() - 0.5f, s.getWidth(), 1.0f);
    g.fillRect (s.getCentreX() - 0.5f, s.getY(), 1.0f, s.getHeight());
    if (live && count > 1)
    {
        juce::Path trace;
        for (int i = 0; i < count; ++i)
        {
            const float x = s.getX() + s.getWidth() * (float) i / (float) (count - 1);
            const float y = s.getCentreY() - juce::jlimit (-1.2f, 1.2f, samples[i]) * s.getHeight() * 0.42f;
            if (i == 0) trace.startNewSubPath (x, y); else trace.lineTo (x, y);
        }
        g.setColour (juce::Colour (0xff6dffa8).withAlpha (0.18f));     // phosphor bloom
        g.strokePath (trace, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colour (0xff8dffbc).withAlpha (0.9f));
        g.strokePath (trace, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // curved glass: a soft reflection
    juce::ColourGradient refl (juce::Colours::white.withAlpha (0.07f), s.getX(), s.getY(), juce::Colours::transparentWhite, s.getX() + s.getWidth() * 0.4f, s.getY() + s.getHeight() * 0.5f, false);
    g.setGradientFill (refl);
    g.fillRect (s);
    juce::ColourGradient vig (juce::Colours::transparentBlack, s.getCentreX(), s.getCentreY(), juce::Colours::black.withAlpha (0.5f), s.getX(), s.getY(), true);
    g.setGradientFill (vig);
    g.fillRect (s);
}

void drawStepKey (juce::Graphics& g, int step, bool on, bool playing, bool inRange, bool hover)
{
    if (! inRange) g.beginTransparencyLayer (0.35f);
    drawLamp (g, stepLamp (step), 3.5f, playing, Col::lampAmber);
    drawKey (g, stepKey (step), on ? 2 : 0, playing && on, hover, step * 131 + 7, false);
    if (! inRange) g.endTransparencyLayer();
}

void drawPatchName (juce::Graphics& g, const juce::String& name, bool hover)
{
    const auto r = patchLcd.reduced (8.0f, 0.0f);
    drawLcdText (g, name, r.withTrimmedRight (14.0f), 11.0f, juce::Justification::centredLeft, hover ? 1.0f : 0.9f);
    juce::Path v;
    const float cx = r.getRight() - 5.0f, cy = r.getCentreY();
    v.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 3.0f);
    g.setColour (juce::Colour (0xff1e261c).withAlpha (0.85f));
    g.fillPath (v);
}
} // namespace Skin
