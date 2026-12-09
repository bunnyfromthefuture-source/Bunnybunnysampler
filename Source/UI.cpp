#include "UI.h"
using namespace juce;

void drawLcdBackground (Graphics& g, Rectangle<float> r)
{
    g.setColour (Colour (0xff0b0c0a));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (Colour (0xff3a3b38));
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    auto in = r.reduced (3.5f);
    g.setGradientFill (ColourGradient (S94Colours::lcdLight, in.getX(), in.getY(), S94Colours::lcdDark, in.getX(), in.getBottom(), false));
    g.fillRoundedRectangle (in, 2.5f);
    g.setColour (Colours::black.withAlpha (0.28f));                       // inner shadow along the top
    g.fillRect (in.getX() + 1.0f, in.getY(), in.getWidth() - 2.0f, 2.5f);
    g.setColour (Colours::white.withAlpha (0.10f));
    g.drawLine (in.getX() + 2.0f, in.getBottom() - 0.5f, in.getRight() - 2.0f, in.getBottom() - 0.5f, 1.0f);
}

S94Look::S94Look()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xff1c1d1a));
    setColour (PopupMenu::textColourId, Colour (0xffd8d6c4));
    setColour (PopupMenu::highlightedBackgroundColourId, S94Colours::orange);
    setColour (PopupMenu::highlightedTextColourId, Colours::black);
    setColour (AlertWindow::backgroundColourId, S94Colours::panel);
    setColour (AlertWindow::textColourId, S94Colours::ink);
    setColour (AlertWindow::outlineColourId, S94Colours::ink);
    setColour (TextButton::buttonColourId, S94Colours::orange);
    setColour (TextButton::textColourOffId, Colours::black);
    setColour (TextEditor::backgroundColourId, S94Colours::lcdLight);
    setColour (TextEditor::textColourId, S94Colours::lcdText);
    setColour (TextEditor::outlineColourId, Colours::black);
    setColour (TextEditor::focusedOutlineColourId, S94Colours::orange);
    setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    setColour (ScrollBar::thumbColourId, Colour (0xff55564a));
    setDefaultSansSerifTypefaceName ("Arial");
}

void S94Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    auto pt = [&] (float ang, float rad) { return Point<float> (c.x + rad * std::sin (ang), c.y - rad * std::cos (ang)); };

    // scale ticks
    g.setColour (S94Colours::ink);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10.0f;
        g.drawLine (Line<float> (pt (a, r * 0.86f), pt (a, r * (i % 5 == 0 ? 1.0f : 0.97f))), i % 5 == 0 ? 2.0f : 1.4f);
    }
    const float kr = r * 0.74f;
    // drop shadow
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (Colours::black.withAlpha (0.10f));
        g.fillEllipse (c.x - kr - (float) i + 1.5f, c.y - kr - (float) i + 3.0f, (kr + (float) i) * 2.0f, (kr + (float) i) * 2.0f);
    }
    // dark rim
    g.setColour (Colour (0xff2a2c2e));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    // knurled edge body
    const float br = kr * 0.97f;
    g.setGradientFill (ColourGradient (Colour (0xfff2f4f5), c.x - br * 0.5f, c.y - br * 0.6f, Colour (0xff868b8e), c.x + br * 0.7f, c.y + br, true));
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (Colours::black.withAlpha (0.28f));
    for (int i = 0; i < 48; ++i)
    {
        const float a = MathConstants<float>::twoPi * (float) i / 48.0f;
        g.drawLine (Line<float> (pt (a, br * 0.88f), pt (a, br * 0.99f)).withShortenedStart (0.0f), 1.0f);
    }
    // cap
    const float cr = br * 0.80f;
    g.setGradientFill (ColourGradient (Colour (0xfffbfcfc), c.x - cr * 0.4f, c.y - cr * 0.6f, Colour (0xffa4a9ac), c.x + cr * 0.6f, c.y + cr * 0.9f, true));
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f, 1.0f);
    // pointer
    const float a = a0 + pos * (a1 - a0);
    g.setColour (Colour (0xff1b1c1d));
    g.drawLine (Line<float> (pt (a, cr * 0.18f), pt (a, cr * 0.97f)), 3.0f);
    g.setColour (Colours::white.withAlpha (0.6f));
    g.drawLine (Line<float> (pt (a + 0.03f, cr * 0.25f), pt (a + 0.03f, cr * 0.9f)), 0.8f);
}

//==============================================================================================
void LcdButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    drawLcdBackground (g, r);
    if (over || down)
    {
        g.setColour (Colours::black.withAlpha (down ? 0.10f : 0.05f));
        g.fillRoundedRectangle (r.reduced (3.5f), 2.5f);
    }
    auto tr = r.reduced (11.0f, 4.0f);
    g.setFont (S94Fonts::lcd (fontH));
    g.setColour (S94Colours::lcdText.withAlpha (0.12f));
    g.drawText (text, tr.translated (1.2f, 1.2f).toNearestInt(), centred ? Justification::centred : Justification::centredLeft, true);
    g.setColour (S94Colours::lcdText);
    g.drawText (text, tr.toNearestInt(), centred ? Justification::centred : Justification::centredLeft, true);
}

void LcdLabel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    drawLcdBackground (g, r);
    auto tr = r.reduced (10.0f, 3.0f);
    g.setFont (S94Fonts::lcd (fontH));
    g.setColour (S94Colours::lcdText);
    g.drawText (text, tr.toNearestInt(), centred ? Justification::centred : Justification::centredLeft, true);
}

void PushButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float dy = down ? 1.0f : 0.0f;
    if (kind == ArrowLeft || kind == ArrowRight)
    {
        g.setColour (Colours::black);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Colour (0xff3a3b38));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        Path p; auto c = r.getCentre().translated (0, dy);
        const float s = jmin (r.getWidth(), r.getHeight()) * 0.22f;
        if (kind == ArrowLeft) p.addTriangle (c.x + s, c.y - s * 1.3f, c.x + s, c.y + s * 1.3f, c.x - s * 1.2f, c.y);
        else                   p.addTriangle (c.x - s, c.y - s * 1.3f, c.x - s, c.y + s * 1.3f, c.x + s * 1.2f, c.y);
        g.setColour (over ? Colours::white : Colour (0xffe8e8e0));
        g.fillPath (p);
        return;
    }
    const bool orange = (kind == Orange);
    auto top = orange ? Colour (0xfff7b45a) : Colour (0xff5a5c5b);
    auto bot = orange ? Colour (0xffe28a22) : Colour (0xff2d2f2e);
    if (down) { top = top.darker (0.25f); bot = bot.darker (0.25f); }
    else if (over) { top = top.brighter (0.12f); bot = bot.brighter (0.08f); }
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0, 1.5f), 5.0f);
    g.setGradientFill (ColourGradient (top, r.getX(), r.getY(), bot, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r.translated (0, dy), 5.0f);
    g.setColour (Colours::black);
    g.drawRoundedRectangle (r.translated (0, dy), 5.0f, 1.6f);
    g.setColour (Colours::white.withAlpha (0.35f));
    g.drawLine (r.getX() + 5, r.getY() + 2.5f + dy, r.getRight() - 5, r.getY() + 2.5f + dy, 1.0f);
    g.setFont (S94Fonts::label (jmin (15.0f, r.getHeight() * 0.42f)));
    g.setColour (orange ? Colours::black : Colour (0xffe9e7d6));
    g.drawText (caption, r.translated (0, dy).toNearestInt(), Justification::centred, false);
}

//==============================================================================================
Knob::Knob (AudioProcessorValueTreeState& apvts, const String& paramId, const String& labelText) : label (labelText)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setMouseDragSensitivity (220);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slider);
}

void Knob::resized() { slider.setBounds (0, 0, getWidth(), getWidth()); }

void Knob::paint (Graphics& g)
{
    const int w = getWidth();
    g.setFont (S94Fonts::label (12.5f));
    g.setColour (S94Colours::ink);
    g.drawText (label, 0, w + 1, w, 16, Justification::centred, false);
    auto lcd = Rectangle<float> (4.0f, (float) w + 19.0f, (float) w - 8.0f, 19.0f);
    drawLcdBackground (g, lcd);
    g.setFont (S94Fonts::lcd (13.0f));
    g.setColour (S94Colours::lcdText);
    g.drawText (slider.getTextFromValue (slider.getValue()), lcd.reduced (4.0f, 0.0f).toNearestInt(), Justification::centred, false);
}

//==============================================================================================
void EnvelopeDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    drawLcdBackground (g, r);
    auto in = r.reduced (10.0f, 12.0f);
    in.removeFromTop (6.0f);

    const float A = (float) sa.getValue(), D = (float) sd.getValue(), S = (float) ss.getValue(), R = (float) sr.getValue();
    const float k = 1.0f + 3.0f * (float) sk.getValue();
    const float wa = 0.25f + std::pow (A / 5.0f, 0.4f), wd = 0.25f + std::pow (D / 10.0f, 0.4f), wh = 0.55f, wr = 0.25f + std::pow (R / 10.0f, 0.4f);
    const float tot = wa + wd + wh + wr;
    const float W = in.getWidth(), H = in.getHeight();
    auto X = [&] (float u) { return in.getX() + u / tot * W; };
    auto Y = [&] (float v) { return in.getBottom() - v * H; };

    Path p; const int N = 28;
    p.startNewSubPath (X (0), Y (0));
    for (int i = 1; i <= N; ++i) { float q = (float) i / N; p.lineTo (X (wa * q), Y (1.0f - std::pow (1.0f - q, k))); }
    for (int i = 1; i <= N; ++i) { float q = (float) i / N; p.lineTo (X (wa + wd * q), Y (S + (1.0f - S) * std::pow (1.0f - q, k))); }
    p.lineTo (X (wa + wd + wh), Y (S));
    for (int i = 1; i <= N; ++i) { float q = (float) i / N; p.lineTo (X (wa + wd + wh + wr * q), Y (S * std::pow (1.0f - q, k))); }

    Path fill (p); fill.lineTo (X (tot), Y (0)); fill.closeSubPath();
    g.setColour (S94Colours::lcdText.withAlpha (0.13f));
    g.fillPath (fill);
    // dotted segment separators + captions
    g.setFont (S94Fonts::lcd (11.0f));
    const float xs[5] = { 0, wa, wa + wd, wa + wd + wh, tot };
    const char* names[4] = { "A", "D", "S", "R" };
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (S94Colours::lcdText.withAlpha (0.4f));
        if (i > 0)
        {
            const float x = X (xs[i]);
            for (float yy = in.getY(); yy < in.getBottom(); yy += 4.0f) g.fillRect (x, yy, 1.0f, 1.5f);
        }
        g.setColour (S94Colours::lcdText.withAlpha (0.8f));
        g.drawText (names[i], Rectangle<float> (X (xs[i]), r.getY() + 3.0f, X (xs[i + 1]) - X (xs[i]), 12.0f).toNearestInt(), Justification::centred, false);
    }
    g.setColour (S94Colours::lcdText);
    g.strokePath (p, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}
