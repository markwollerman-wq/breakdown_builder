// WOLLER family look: shiny black with neon red (shared by the WOLLER plugins).
#pragma once
#include <JuceHeader.h>

namespace woller
{
const juce::Colour bg { 0xff0a0a0c }, panel { 0xff141418 }, panel2 { 0xff1b1b21 }, line { 0xff2a2a32 };
const juce::Colour red { 0xffff1f3d }, redDim { 0xff7a1020 }, text { 0xfff2f2f4 }, grey { 0xff8a8a94 };

class Look : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (13.0f)); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::Font (juce::FontOptions (juce::jmin (14.0f, (float) h * 0.45f), juce::Font::bold)); }
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
};

void shinyPanel (juce::Graphics&, juce::Rectangle<float>, float corner = 6.0f);

inline juce::Font wfont (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
inline Look::Look()
{
    setColour (juce::ResizableWindow::backgroundColourId, bg);
    setColour (juce::TextButton::buttonColourId, panel2);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ComboBox::backgroundColourId, panel2);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::arrowColourId, red);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, redDim);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, panel2);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, redDim);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, red);
    setColour (juce::TextEditor::backgroundColourId, bg);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, redDim);
    setColour (juce::TextEditor::focusedOutlineColourId, red);
}

inline void shinyPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    juce::ColourGradient gr (panel2, r.getX(), r.getY(), panel, r.getX(), r.getBottom(), false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, corner);
    // top gloss
    juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.06f), r.getX(), r.getY(), juce::Colours::transparentWhite, r.getX(), r.getY() + juce::jmin (18.0f, r.getHeight() * 0.5f), false);
    g.setGradientFill (gloss);
    g.fillRoundedRectangle (r.reduced (1.0f), corner);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

inline void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const bool big = (bool) b.getProperties().getWithDefault ("big", false);
    if (on || big)
    {
        // glowing red
        g.setColour (red.withAlpha (big ? 0.28f : 0.22f));
        g.fillRoundedRectangle (r.expanded (1.0f), 7.0f);
        juce::ColourGradient gr (on ? red.brighter (0.15f) : redDim.brighter (0.3f), r.getX(), r.getY(), on ? redDim : redDim.darker (0.5f), r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r.reduced (1.0f), 6.0f);
    }
    else
    {
        juce::ColourGradient gr (panel2.brighter (over ? 0.12f : 0.05f), r.getX(), r.getY(), panel.darker (0.2f), r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRoundedRectangle (r.reduced (2.0f).withHeight (r.getHeight() * 0.42f), 5.0f);
    g.setColour (down ? juce::Colours::white : (on || over || big) ? red : redDim);
    g.drawRoundedRectangle (r, 6.0f, (on || big) ? 1.6f : 1.0f);
    if (! b.isEnabled())
    {
        g.setColour (bg.withAlpha (0.72f));
        g.fillRoundedRectangle (r.expanded (1.0f), 6.0f);
    }
}

inline void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? juce::Colours::white : text);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
}

inline void Look::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    juce::ColourGradient gr (panel2.brighter (0.05f), 0.0f, 0.0f, panel.darker (0.2f), 0.0f, (float) h, false);
    g.setGradientFill (gr);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (box.hasKeyboardFocus (true) ? red : redDim);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (red);
    g.fillPath (arrow);
}

inline void Look::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
    l.setFont (getComboBoxFont (box));
}

inline void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f, cx = r.getCentreX(), cy = r.getCentreY();
    const float ang = a0 + pos * (a1 - a0);
    juce::Path track, val;
    track.addCentredArc (cx, cy, rad - 2.0f, rad - 2.0f, 0.0f, a0, a1, true);
    val.addCentredArc (cx, cy, rad - 2.0f, rad - 2.0f, 0.0f, a0, ang, true);
    g.setColour (line);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (red.withAlpha (0.3f));
    g.strokePath (val, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (red);
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float kr = rad - 7.0f;
    juce::ColourGradient kg (panel2.brighter (0.25f), cx, cy - kr, bg, cx, cy + kr, false);
    g.setGradientFill (kg);
    g.fillEllipse (cx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (line);
    g.drawEllipse (cx - kr, cy - kr, kr * 2.0f, kr * 2.0f, 1.0f);
    juce::Path tick;
    tick.addRoundedRectangle (-1.5f, -kr + 2.0f, 3.0f, kr * 0.5f, 1.5f);
    g.setColour (juce::Colours::white);
    g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (cx, cy));
}

inline void Look::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (panel);
    g.setColour (redDim);
    g.drawRect (0, 0, w, h);
}
} // namespace woller
