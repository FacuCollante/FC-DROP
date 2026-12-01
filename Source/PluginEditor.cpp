#include "PluginEditor.h"
#include <BinaryData.h>

//==============================================================================
// Dibujo de LEDs e interruptor encima de la foto

static void drawLed (juce::Graphics& g, float cx, float cy, float r, bool lit)
{
    if (lit)
    {
        // halo
        const float gr = r * 2.6f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff2a1a).withAlpha (0.50f), cx, cy,
                                                 juce::Colour (0xffff2a1a).withAlpha (0.0f), cx + gr, cy, true));
        g.fillEllipse (cx - gr, cy - gr, 2.0f * gr, 2.0f * gr);

        // lente encendido
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff8a70), cx - r * 0.25f, cy - r * 0.30f,
                                                 juce::Colour (0xffd40a0a), cx + r * 0.95f, cy + r * 0.95f, true));
        g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);

        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillEllipse (cx - r * 0.55f, cy - r * 0.62f, r * 0.55f, r * 0.38f);
    }
    else
    {
        // lente apagado
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5e1212), cx - r * 0.25f, cy - r * 0.30f,
                                                 juce::Colour (0xff230606), cx + r * 0.95f, cy + r * 0.95f, true));
        g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);

        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.fillEllipse (cx - r * 0.55f, cy - r * 0.62f, r * 0.55f, r * 0.38f);
    }
}

static void drawToggle (juce::Graphics& g, float cx, float cy, float r, bool leverUp)
{
    // aro cromado
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f4f4), cx - r * 0.7f, cy - r * 0.7f,
                                             juce::Colour (0xff6a6a6a), cx + r * 0.7f, cy + r * 0.7f, false));
    g.fillEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);

    g.setColour (juce::Colour (0xff8c8c8c));
    g.drawEllipse (cx - r * 0.84f, cy - r * 0.84f, r * 1.68f, r * 1.68f, r * 0.06f);

    // hueco interior
    const float ri = r * 0.66f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3c3c), cx, cy - ri,
                                             juce::Colour (0xff050505), cx, cy + ri, false));
    g.fillEllipse (cx - ri, cy - ri, 2.0f * ri, 2.0f * ri);

    // palanca: arriba = ON (momentary), abajo = OFF
    const float dir = leverUp ? -1.0f : 1.0f;
    juce::Path lever;
    lever.startNewSubPath (cx, cy);
    lever.lineTo (cx, cy + dir * r * 0.72f);

    const auto stroke = [&] (float w) { return juce::PathStrokeType (w, juce::PathStrokeType::curved,
                                                                      juce::PathStrokeType::rounded); };
    g.setColour (juce::Colour (0xff4a4a4a));
    g.strokePath (lever, stroke (r * 0.36f));
    g.setColour (juce::Colour (0xffd2d2d2));
    g.strokePath (lever, stroke (r * 0.26f));
    g.setColour (juce::Colours::white.withAlpha (0.75f));
    g.strokePath (lever, stroke (r * 0.08f), juce::AffineTransform::translation (-r * 0.06f, 0.0f));
}

//==============================================================================
static juce::Image loadBackground()
{
    return juce::ImageCache::getFromMemory (BinaryData::FC_DROP_jpg, BinaryData::FC_DROP_jpgSize);
}

FCDropEditor::FCDropEditor (FCDropProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), bg (loadBackground())
{
    addAndMakeVisible (knob);
    addAndMakeVisible (footswitch);
    addAndMakeVisible (momentaryHit);

    knobAtt = std::make_unique<SliderAtt> (proc.apvts, "interval", knob);

    // Pedal de pie: normal = alterna ON/OFF; con MOMENTARY ON = activo solo mientras lo mantenes apretado
    footswitch.circular = true;
    footswitch.showPressed = true;
    footswitch.onDown = [this]
    {
        if (getBool ("momentary")) setBool ("active", true);
        else                       setBool ("active", ! getBool ("active"));
    };
    footswitch.onUp = [this]
    {
        if (getBool ("momentary")) setBool ("active", false);
    };

    // Interruptor MOMENTARY ON/OFF
    momentaryHit.onDown = [this]
    {
        const bool now = ! getBool ("momentary");
        setBool ("momentary", now);
        if (now) setBool ("active", false);   // en modo momentary arranca apagado
    };

    setResizable (true, true);
    setResizeLimits (layout::minW, (int) (layout::minW * layout::imgH / layout::imgW),
                     layout::maxW, (int) (layout::maxW * layout::imgH / layout::imgW));
    getConstrainer()->setFixedAspectRatio ((double) layout::imgW / (double) layout::imgH);
    setSize (layout::defaultW, (int) (layout::defaultW * layout::imgH / layout::imgW));

    shownInterval  = getInterval();
    shownActive    = getBool ("active");
    shownMomentary = getBool ("momentary");
    startTimerHz (60);
}

FCDropEditor::~FCDropEditor()
{
    stopTimer();
}

bool FCDropEditor::getBool (const char* id) const
{
    return proc.apvts.getRawParameterValue (id)->load() > 0.5f;
}

void FCDropEditor::setBool (const char* id, bool value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (value ? 1.0f : 0.0f);
        prm->endChangeGesture();
    }
}

int FCDropEditor::getInterval() const
{
    return juce::jlimit (0, FCDropProcessor::numPositions - 1,
                         (int) std::lround (proc.apvts.getRawParameterValue ("interval")->load()));
}

juce::Rectangle<int> FCDropEditor::scaled (float x, float y, float w, float h) const
{
    const float s = (float) getWidth() / layout::imgW;
    return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
}

void FCDropEditor::resized()
{
    knob.setBounds (scaled (layout::knobX - layout::knobHit, layout::knobY - layout::knobHit,
                            2 * layout::knobHit, 2 * layout::knobHit));

    footswitch.setBounds (scaled (layout::footX - layout::footHit, layout::footY - layout::footHit,
                                  2 * layout::footHit, 2 * layout::footHit));

    momentaryHit.setBounds (scaled (layout::togBoxX, layout::togBoxY, layout::togBoxW, layout::togBoxH));
}

void FCDropEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const float s = bounds.getWidth() / layout::imgW;

    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (bg, bounds, juce::RectanglePlacement::stretchToFit);

    // LEDs 1..7, OCT, OCT DRY: se enciende solo el de la posicion elegida
    for (int i = 0; i < FCDropProcessor::numPositions; ++i)
        drawLed (g, layout::ledX[i] * s, layout::ledY[i] * s, layout::ledR * s, i == shownInterval);

    // LED de estado del efecto
    drawLed (g, layout::statusX * s, layout::statusY * s, layout::statusR * s, shownActive);

    // Interruptor MOMENTARY
    drawToggle (g, layout::togX * s, layout::togY * s, layout::togR * s, shownMomentary);
}

void FCDropEditor::timerCallback()
{
    knob.animate();

    const int  interval  = getInterval();
    const bool active    = getBool ("active");
    const bool momentary = getBool ("momentary");

    if (interval != shownInterval || active != shownActive || momentary != shownMomentary)
    {
        shownInterval  = interval;
        shownActive    = active;
        shownMomentary = momentary;
        repaint();
    }
}
