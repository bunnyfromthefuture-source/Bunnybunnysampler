// Look & feel and small custom widgets in the style of the reference picture
// (cream panels, black bezel, olive liquid-crystal displays, knurled silver knobs, orange push buttons).
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <BinaryData.h>

namespace S94Colours
{
    const juce::Colour panel      { 0xffcdc7c3 };
    const juce::Colour panelLight { 0xffdad6d1 };
    const juce::Colour panelDark  { 0xff9f9d99 };
    const juce::Colour body       { 0xffb9b3ae };
    const juce::Colour ink        { 0xff141414 };
    const juce::Colour lcdLight   { 0xffc3c0a6 };
    const juce::Colour lcdDark    { 0xffa9a68b };
    const juce::Colour lcdText    { 0xff17190f };
    const juce::Colour orange     { 0xffed9d3f };
    const juce::Colour ledOn      { 0xffe75930 };
    const juce::Colour ledOff     { 0xff4a1d12 };
    const juce::Colour teal       { 0xff2cc3ae };
    const juce::Colour pink       { 0xffe0197d };
    const juce::Colour navy       { 0xff1a1a5a };
}

struct S94Fonts
{
    static juce::Typeface::Ptr lcdFace()
    {
        static auto* t = new juce::Typeface::Ptr (juce::Typeface::createSystemTypefaceFor (BinaryData::AnonymousProBold_ttf, (size_t) BinaryData::AnonymousProBold_ttfSize));
        return *t;
    }
    static juce::Typeface::Ptr labelFace()
    {
        static auto* t = new juce::Typeface::Ptr (juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansSemiBold_ttf, (size_t) BinaryData::FiraSansSemiBold_ttfSize));
        return *t;
    }
    static juce::Font lcd (float h)   { return juce::Font (lcdFace()).withHeight (h); }
    static juce::Font label (float h) { return juce::Font (labelFace()).withHeight (h); }
};

void drawLcdBackground (juce::Graphics& g, juce::Rectangle<float> r);

class S94Look : public juce::LookAndFeel_V4
{
public:
    S94Look();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
};

// olive LCD that behaves like a button (click opens menus)
class LcdButton : public juce::Button
{
public:
    explicit LcdButton (const juce::String& name = {}) : juce::Button (name) {}
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void setFontHeight (float h) { fontH = h; }
    void setCentred (bool c) { centred = c; }
    void paintButton (juce::Graphics& g, bool over, bool down) override;
private:
    juce::String text; float fontH = 19.0f; bool centred = false;
};

// plain (non clickable) LCD text
class LcdLabel : public juce::Component
{
public:
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void setFontHeight (float h) { fontH = h; }
    void setCentred (bool c) { centred = c; }
    void paint (juce::Graphics& g) override;
private:
    juce::String text; float fontH = 17.0f; bool centred = false;
};

class PushButton : public juce::Button
{
public:
    enum Kind { Orange, Grey, ArrowLeft, ArrowRight };
    PushButton (const juce::String& label, Kind k) : juce::Button (label), kind (k), caption (label) {}
    void setCaption (const juce::String& c) { if (c != caption) { caption = c; repaint(); } }
    void paintButton (juce::Graphics& g, bool over, bool down) override;
private:
    Kind kind; juce::String caption;
};

// rotary knob + printed label + small LCD read-out
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramId, const juce::String& labelText);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    std::function<void()> onChange;          // called whenever the knob value changes (from the mouse, the host or a preset)
private:
    juce::String label;
    bool isKnee = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
};

// ADSR + knee picture
class EnvelopeDisplay : public juce::Component
{
public:
    EnvelopeDisplay (juce::Slider& a, juce::Slider& d, juce::Slider& s, juce::Slider& r, juce::Slider& k)
        : sa (a), sd (d), ss (s), sr (r), sk (k) {}
    void paint (juce::Graphics&) override;
    void refreshIfChanged();                 // repaints only when one of the five knobs moved
private:
    juce::Slider &sa, &sd, &ss, &sr, &sk;
    double last[5] = { -1e9, -1e9, -1e9, -1e9, -1e9 };
};

// stereo output meter, +6 ... -24 dB, segments at 0 dB and above are red
class LevelMeter : public juce::Component
{
public:
    void setLevels (float leftLinear, float rightLinear);
    void paint (juce::Graphics&) override;
private:
    float dbL = -100.0f, dbR = -100.0f;
};
