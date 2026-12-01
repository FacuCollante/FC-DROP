#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <functional>
#include "PluginProcessor.h"

// Coordenadas en pixeles de la imagen original (848 x 1264).
// Si cambias la imagen, solo hay que ajustar estas constantes.
namespace layout
{
    constexpr float imgW = 848.0f, imgH = 1264.0f;

    // tamano de la ventana (ancho en pixeles; el alto sale de la proporcion de la imagen)
    constexpr int minW = 424, defaultW = 500, maxW = 1100;

    // perilla selectora
    constexpr float knobX = 426.0f, knobY = 384.5f;
    constexpr float knobR   = 34.0f;    // radio de la tapa que se redibuja
    constexpr float knobHit = 42.0f;    // zona donde se agarra con el mouse
    constexpr float knobStartDeg = -120.0f, knobStepDeg = 30.0f;   // 9 posiciones: -120 .. +120

    // LEDs de intervalo: 1 2 3 4 5 6 7 OCT OCT-DRY
    constexpr float ledX[9] = { 304.3f, 334.3f, 363.7f, 393.3f, 423.0f, 452.0f, 481.7f, 510.7f, 545.0f };
    constexpr float ledY[9] = { 425.0f, 442.7f, 460.3f, 478.0f, 494.0f, 511.3f, 528.3f, 545.0f, 545.3f };
    constexpr float ledR    = 10.2f;

    // LED de estado (arriba del pedal de pie)
    constexpr float statusX = 424.3f, statusY = 724.5f, statusR = 12.8f;

    // interruptor MOMENTARY ON/OFF
    constexpr float togX = 527.0f, togY = 452.0f, togR = 23.5f;
    constexpr float togBoxX = 490.0f, togBoxY = 385.0f, togBoxW = 73.0f, togBoxH = 117.0f;

    // pedal de pie
    constexpr float footX = 424.0f, footY = 798.0f, footHit = 46.0f;
}

// Perilla selectora de 9 posiciones. La foto trae la perilla lisa, asi que se
// redibuja la tapa con un indicador blanco que gira (con animacion).
class DropKnob : public juce::Slider
{
public:
    DropKnob()
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        setMouseDragSensitivity (140);
        setScrollWheelEnabled (true);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        displayAngle = targetAngle();
    }

    // se llama desde el timer del editor: acerca el indicador a la posicion real
    void animate()
    {
        const float target = targetAngle();
        if (std::abs (target - displayAngle) < 0.05f)
        {
            if (displayAngle != target) { displayAngle = target; repaint(); }
            return;
        }
        displayAngle += (target - displayAngle) * 0.35f;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b  = getLocalBounds().toFloat();
        const auto c  = b.getCentre();
        const float r = b.getWidth() * 0.5f * layout::knobR / layout::knobHit;

        // cuerpo oscuro con brillo suave
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4a), c.x - r * 0.35f, c.y - r * 0.45f,
                                                 juce::Colour (0xff060606), c.x + r * 0.9f, c.y + r * 0.9f, true));
        g.fillEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r);

        g.setColour (juce::Colour (0xff000000));
        g.drawEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r, r * 0.05f);

        g.setColour (juce::Colour (0xff1c1c1c));
        g.drawEllipse (c.x - r * 0.78f, c.y - r * 0.78f, r * 1.56f, r * 1.56f, r * 0.04f);

        // indicador
        const float a = juce::degreesToRadians (displayAngle);
        const float x0 = c.x + std::sin (a) * r * 0.30f, y0 = c.y - std::cos (a) * r * 0.30f;
        const float x1 = c.x + std::sin (a) * r * 0.86f, y1 = c.y - std::cos (a) * r * 0.86f;

        juce::Path line;
        line.startNewSubPath (x0, y0);
        line.lineTo (x1, y1);
        g.setColour (juce::Colour (0xfff2f2f2));
        g.strokePath (line, juce::PathStrokeType (r * 0.13f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

private:
    float targetAngle() const
    {
        return layout::knobStartDeg + (float) std::lround (getValue()) * layout::knobStepDeg;
    }

    float displayAngle = layout::knobStartDeg;
};

// Zona clickeable invisible (pedal de pie / interruptor momentary)
class HitArea : public juce::Component
{
public:
    HitArea() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    std::function<void()> onDown, onUp;
    bool circular = false, showPressed = false;

    bool hitTest (int x, int y) override
    {
        if (! circular)
            return true;
        const auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom (juce::Point<float> ((float) x, (float) y)) <= (float) getWidth() * 0.5f;
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        isDown = true;
        if (onDown) onDown();
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        isDown = false;
        if (onUp) onUp();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (showPressed && isDown)
        {
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.fillEllipse (getLocalBounds().toFloat().reduced ((float) getWidth() * 0.10f));
        }
    }

private:
    bool isDown = false;
};

class FCDropEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit FCDropEditor (FCDropProcessor&);
    ~FCDropEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    juce::Rectangle<int> scaled (float x, float y, float w, float h) const;
    bool getBool (const char* id) const;
    void setBool (const char* id, bool value);
    int  getInterval() const;

    FCDropProcessor& proc;
    juce::Image bg;

    DropKnob knob;
    HitArea  footswitch, momentaryHit;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAtt> knobAtt;

    int  shownInterval = 1;
    bool shownActive = true, shownMomentary = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FCDropEditor)
};
