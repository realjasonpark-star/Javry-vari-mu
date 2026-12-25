#include "PluginEditor.h"
#include "BinaryData.h"

#include <cmath>

//==============================================================================
namespace
{
    inline float degToRad (float degrees) noexcept
    {
        return degrees * juce::MathConstants<float>::pi / 180.0f;
    }

    juce::Font makeFont (float height, bool bold)
    {
        juce::FontOptions opts (height);
        if (bold)
            opts = opts.withStyle ("Bold");
        return juce::Font (opts);
    }
}

//==============================================================================
// KnobSlider
//==============================================================================
JavryVariMuAudioProcessorEditor::KnobSlider::KnobSlider (bool discreteKnob)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      discrete (discreteKnob)
{
    // design sweep: -135 .. +135 degrees, 0 deg = 12 o'clock, clockwise positive
    setRotaryParameters (degToRad (-135.0f), degToRad (135.0f), true);
    setMouseDragSensitivity (discrete ? 180 : 220);
    setWantsKeyboardFocus (false);
    setScrollWheelEnabled (true);
    setVelocityBasedMode (false);
    setSliderSnapsToMousePosition (false);
    setDoubleClickReturnValue (false, 0.0);
}

void JavryVariMuAudioProcessorEditor::KnobSlider::paint (juce::Graphics& g)
{
    const float k = (float) getWidth() / kKnobBox;          // design px -> local px
    const juce::Point<float> centre = getLocalBounds().toFloat().getCentre();

    const double vmin = getMinimum();
    const double vmax = getMaximum();
    const double v = getValue();
    float t = (float) juce::jlimit (0.0, 1.0, (v - vmin) / juce::jmax (1.0e-9, vmax - vmin));
    if (discrete)
        t = juce::jlimit (0.0f, 4.0f, (float) std::lround (v)) / 4.0f;

    const float ang = degToRad (-135.0f + 270.0f * t);
    const float dx = std::sin (ang), dy = -std::cos (ang);

    const juce::Point<float> a (centre.x + dx * kPtrR0 * k, centre.y + dy * kPtrR0 * k);
    const juce::Point<float> b (centre.x + dx * kPtrR1 * k, centre.y + dy * kPtrR1 * k);

    // soft shadow
    g.setColour (juce::Colour::fromRGBA (6, 4, 12, 170));
    g.drawLine ({ a.translated (1.2f * k, 1.4f * k), b.translated (1.2f * k, 1.4f * k) }, kPtrW * k * 1.12f);

    // ivory pointer
    g.setColour (juce::Colour::fromRGBA (246, 241, 255, 255));
    g.drawLine ({ a, b }, kPtrW * k);

    // hub dot
    g.setColour (juce::Colour::fromRGBA (236, 228, 250, 255));
    g.fillEllipse (juce::Rectangle<float> (4.6f * k, 4.6f * k).withCentre (centre));
}

//==============================================================================
// ToggleLever
//==============================================================================
JavryVariMuAudioProcessorEditor::ToggleLever::ToggleLever (const juce::String& name, juce::Colour ledColour)
    : juce::Button (name), led (ledColour)
{
    setClickingTogglesState (true);
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
}

void JavryVariMuAudioProcessorEditor::ToggleLever::paintButton (juce::Graphics& g, bool highlighted,
                                                                 bool down)
{
    const float k = (float) getWidth() / kToggleBoxW;        // design px -> local px
    const float cx = (float) getWidth() * 0.5f;
    const float slotY = 34.0f * k;                           // lever row in the box
    const float ledY  = slotY + kLedDy * k;
    const bool on = getToggleState();

    // ---- lever shadow + chrome bat ----------------------------------------------------
    const float lx = cx + (on ? kLeverDx : -kLeverDx) * k;

    g.setColour (juce::Colour::fromRGBA (4, 2, 10, 150));
    g.fillEllipse (juce::Rectangle<float> (17.0f * k, 22.0f * k)
                       .withCentre ({ lx + 0.8f * k, slotY + 1.2f * k }));

    {
        const juce::Rectangle<float> bat (lx - 7.2f * k, slotY - 10.4f * k, 14.4f * k, 20.8f * k);
        juce::ColourGradient grad (juce::Colour::fromRGBA (238, 232, 250, 255), lx, slotY - 10.4f * k,
                                   juce::Colour::fromRGBA (64, 54, 84, 255), lx, slotY + 10.4f * k, false);
        grad.addColour (0.42, juce::Colour::fromRGBA (150, 140, 172, 255));
        g.setGradientFill (grad);
        g.fillEllipse (bat);
        g.setColour (juce::Colour::fromRGBA (40, 30, 56, 220));
        g.drawEllipse (bat, 1.0f * k);
        // highlight streak
        g.setColour (juce::Colour::fromRGBA (255, 252, 255, 150));
        g.drawLine ({ lx - 2.7f * k, slotY - 6.8f * k, lx - 2.9f * k, slotY + 1.0f * k }, 1.5f * k);
    }

    // hover / press feedback: faint ring around the slot
    if (down || highlighted)
    {
        g.setColour (juce::Colour::fromRGBA (236, 228, 255, down ? 150 : 70));
        g.drawRoundedRectangle (juce::Rectangle<float> (24.0f * k, 9.0f * k).withCentre ({ cx, slotY }),
                                9.0f * k, 1.1f * k);
    }

    // ---- LED ----------------------------------------------------------------------------
    if (on)
    {
        // soft glow
        juce::ColourGradient glow (led.withAlpha (0.50f), cx, ledY, led.withAlpha (0.0f), cx + 11.0f * k, ledY, true);
        glow.addColour (0.45, led.withAlpha (0.26f));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (22.0f * k, 22.0f * k).withCentre ({ cx, ledY }));

        g.setColour (led.darker (0.10f).withAlpha (1.0f));
        g.fillEllipse (juce::Rectangle<float> (2.0f * kLedR * k, 2.0f * kLedR * k).withCentre ({ cx, ledY }));
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.fillEllipse (juce::Rectangle<float> (2.6f * k, 2.2f * k)
                           .withCentre ({ cx - 1.4f * k, ledY - 1.5f * k }));
    }
    else
    {
        const juce::Colour dim = led.withSaturation (0.55f).withBrightness (0.20f);
        g.setColour (dim);
        g.fillEllipse (juce::Rectangle<float> (2.0f * kLedR * k, 2.0f * kLedR * k).withCentre ({ cx, ledY }));
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.fillEllipse (juce::Rectangle<float> (2.4f * k, 1.8f * k)
                           .withCentre ({ cx - 1.3f * k, ledY - 1.5f * k }));
    }
}

//==============================================================================
// Editor
//==============================================================================
JavryVariMuAudioProcessorEditor::JavryVariMuAudioProcessorEditor (JavryVariMuAudioProcessor& p)
    : juce::AudioProcessorEditor (&p),
      processorRef (p)
{
    backgroundImage = juce::ImageCache::getFromMemory (BinaryData::panel_bg_png, BinaryData::panel_bg_pngSize);

    auto& apvts = processorRef.apvts;

    // ---- ten knobs ---------------------------------------------------------------------
    const float recMin = 0.0f, recMax = 4.0f;
    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[i];
        knobs[(size_t) i] = std::make_unique<KnobSlider> (kd.discrete);
        KnobSlider& ks = *knobs[(size_t) i];

        if (kd.discrete)
        {
            ks.setRange (recMin, recMax, 1.0);
            ks.setDoubleClickReturnValue (true, 2.0);        // 0.6 s
        }
        else if (std::strcmp (kd.id, JavryVariMuAudioProcessor::paramDualInput) == 0)
        {
            ks.setRange (0.0, 12.0, 0.1);
            ks.setDoubleClickReturnValue (true, 0.0);
        }
        else if (std::strcmp (kd.id, JavryVariMuAudioProcessor::paramThresholdL) == 0
                 || std::strcmp (kd.id, JavryVariMuAudioProcessor::paramThresholdR) == 0)
        {
            ks.setRange (-40.0, 6.0, 0.1);
            ks.setDoubleClickReturnValue (true, -20.0);
        }
        else if (std::strcmp (kd.id, JavryVariMuAudioProcessor::paramAttackL) == 0
                 || std::strcmp (kd.id, JavryVariMuAudioProcessor::paramAttackR) == 0)
        {
            ks.setRange (25.0, 70.0, 0.5);
            ks.setDoubleClickReturnValue (true, 40.0);
        }
        else if (std::strcmp (kd.id, JavryVariMuAudioProcessor::paramMix) == 0)
        {
            ks.setRange (0.0, 100.0, 0.1);
            ks.setDoubleClickReturnValue (true, 100.0);
        }
        else  // output L / R
        {
            ks.setRange (-12.0, 24.0, 0.1);
            ks.setDoubleClickReturnValue (true, 0.0);
        }

        addAndMakeVisible (ks);
        knobAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, kd.id, ks);
    }

    // ---- seven toggles ------------------------------------------------------------------
    for (int i = 0; i < 7; ++i)
    {
        const ToggleDef& td = kToggles[i];
        toggles[(size_t) i] = std::make_unique<ToggleLever> (td.id, juce::Colour (td.ledArgb));
        addAndMakeVisible (*toggles[(size_t) i]);
        toggleAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            apvts, td.id, *toggles[(size_t) i]);
    }

    // ---- resizable with locked aspect ratio (1408 : 704 = 2.0, the 2U faceplate) --------
    aspectConstrainer = std::make_unique<juce::ComponentBoundsConstrainer>();
    aspectConstrainer->setFixedAspectRatio ((double) kDesignWidth / (double) kDesignHeight);
    setConstrainer (aspectConstrainer.get());
    setResizable (true, true);
    setResizeLimits (480, 240, 2112, 1056);

    setOpaque (true);
    setSize (kDefaultWidth, kDefaultHeight);

    timerCallback();          // initial values / needles
    startTimerHz (60);        // 60 Hz needle refresh
}

JavryVariMuAudioProcessorEditor::~JavryVariMuAudioProcessorEditor()
{
    stopTimer();
    setConstrainer (nullptr);
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::repaintDesign (float x, float y, float w, float h)
{
    const float sc = designScale();
    repaint (juce::Rectangle<int> (juce::roundToInt (x * sc), juce::roundToInt (y * sc),
                                   juce::roundToInt (w * sc), juce::roundToInt (h * sc)).expanded (2));
}

juce::String JavryVariMuAudioProcessorEditor::formatValue (const KnobDef& k, float v)
{
    const juce::String id (k.id);

    if (id == JavryVariMuAudioProcessor::paramRecoveryL || id == JavryVariMuAudioProcessor::paramRecoveryR)
    {
        static const char* rec[] = { "0.2 s", "0.4 s", "0.6 s", "4.0 s", "8.0 s" };
        return rec[juce::jlimit (0, 4, (int) std::lround (v))];
    }
    if (id == JavryVariMuAudioProcessor::paramAttackL || id == JavryVariMuAudioProcessor::paramAttackR)
        return juce::String (juce::roundToInt (v)) + " ms";
    if (id == JavryVariMuAudioProcessor::paramMix)
        return juce::String (juce::roundToInt (v)) + " %";

    // dB values
    const float rounded = std::round (v * 10.0f) / 10.0f;
    return (rounded > 0.0f ? "+" : "") + juce::String (rounded, 1) + " dB";
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::timerCallback()
{
    auto& apvts = processorRef.apvts;

    // ---- needles (VU-ballistic GR published by the DSP) ---------------------------------
    float gr[2] = { processorRef.getMeterGrDb (0), processorRef.getMeterGrDb (1) };
    for (int ch = 0; ch < 2; ++ch)
    {
        const float v = juce::jlimit (0.0f, 16.0f, gr[ch]);
        needleDb[(size_t) ch] = v;
        if (firstTick || std::abs (v - needlePainted[(size_t) ch]) > 0.012f)
        {
            needlePainted[(size_t) ch] = v;
            repaintDesign (kMeterX0[ch] + 6.0f, kMeterY0 + 6.0f,
                           kMeterX1[ch] - kMeterX0[ch] - 12.0f, kMeterY1 - kMeterY0 - 12.0f);
        }
    }

    // ---- channel LEDs ----------------------------------------------------------------------
    for (int ch = 0; ch < 2; ++ch)
    {
        const float b = (gr[ch] > 0.05f) ? juce::jlimit (0.25f, 1.0f, 0.30f + gr[ch] / 6.0f) : 0.0f;
        if (firstTick || std::abs (b - chanLedPainted[(size_t) ch]) > 0.02f)
        {
            chanLedPainted[(size_t) ch] = b;
            chanLed[ch] = b;
            repaintDesign (kChanLedX[ch] - 14.0f, kChanLedY - 14.0f, 28.0f, 28.0f);
        }
    }

    // ---- knob value read-outs ---------------------------------------------------------------
    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[i];
        const float v = apvts.getRawParameterValue (kd.id)->load (std::memory_order_relaxed);
        if (firstTick || std::abs (v - knobValsPainted[(size_t) i]) > 1.0e-4f)
        {
            knobValsPainted[(size_t) i] = v;
            knobVals[(size_t) i] = v;
            const float cx = kCols[kd.col];
            const float vy = kValueY[kd.row];
            repaintDesign (cx - 34.0f, vy - 9.0f, 68.0f, 18.0f);
        }
    }

    firstTick = false;
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::resized()
{
    const float sc = designScale();

    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[i];
        const float cx = kCols[kd.col];
        const float cy = kRowY[kd.row];
        knobs[(size_t) i]->setBounds (juce::roundToInt ((cx - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt ((cy - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt (kKnobBox * sc),
                                      juce::roundToInt (kKnobBox * sc));
    }

    for (int i = 0; i < 7; ++i)
    {
        const ToggleDef& td = kToggles[i];
        toggles[(size_t) i]->setBounds (juce::roundToInt ((td.x - kToggleBoxW * 0.5f) * sc),
                                        juce::roundToInt ((td.y - 34.0f) * sc),
                                        juce::roundToInt (kToggleBoxW * sc),
                                        juce::roundToInt (kToggleBoxH * sc));
    }
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float sc = designScale();

    juce::Graphics::ScopedSaveState saved (g);
    g.addTransform (juce::AffineTransform::scale (sc));

    // tiny rounded panel corners of the PNG are transparent -> black behind
    g.setColour (juce::Colours::black);
    g.fillRect (0.0f, 0.0f, (float) kDesignWidth, (float) kDesignHeight);

    // photo-real 2U faceplate (1408 x 704 native design grid, 2:1)
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (backgroundImage, 0, 0, kDesignWidth, kDesignHeight,
                 0, 0, backgroundImage.getWidth(), backgroundImage.getHeight());

    // live needles (over the meter faces, under the child knobs/toggles)
    paintNeedle (g, 0, needleDb[0]);
    paintNeedle (g, 1, needleDb[1]);

    // channel LEDs under the meters
    paintChannelLed (g, 0, chanLed[0]);
    paintChannelLed (g, 1, chanLed[1]);

    // value read-outs under the knobs
    paintValueTexts (g);
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paintNeedle (juce::Graphics& g, int ch, float grDb) const
{
    const float ang = degToRad (meterAngleDeg (grDb));
    const float dx = std::sin (ang), dy = -std::cos (ang);
    const float nx = std::cos (ang), ny = std::sin (ang);
    const float px = kPivotX[ch], py = kPivotY;

    juce::Path needle;
    needle.startNewSubPath (px + nx * kNeedleBase, py + ny * kNeedleBase);
    needle.lineTo (px + dx * kNeedleLen + nx * kNeedleTip, py + dy * kNeedleLen + ny * kNeedleTip);
    needle.lineTo (px + dx * kNeedleLen - nx * kNeedleTip, py + dy * kNeedleLen - ny * kNeedleTip);
    needle.lineTo (px - nx * kNeedleBase, py - ny * kNeedleBase);
    needle.closeSubPath();

    // soft shadow
    {
        juce::Path sh (needle);
        sh.applyTransform (juce::AffineTransform::translation (1.6f, 1.0f));
        g.setColour (juce::Colour::fromRGBA (30, 20, 30, 70));
        g.fillPath (sh);
    }
    g.setColour (juce::Colour::fromRGBA (22, 16, 24, 255));
    g.fillPath (needle);

    // hub cap
    g.setColour (juce::Colour::fromRGBA (40, 32, 50, 255));
    g.fillEllipse (juce::Rectangle<float> (10.4f, 10.4f).withCentre ({ px, py }));
    g.setColour (juce::Colour::fromRGBA (200, 190, 216, 255));
    g.fillEllipse (juce::Rectangle<float> (4.4f, 4.4f).withCentre ({ px, py }));
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paintChannelLed (juce::Graphics& g, int ch, float brightness) const
{
    const float cx = kChanLedX[ch], cy = kChanLedY;
    const float b = juce::jlimit (0.0f, 1.0f, brightness);
    const juce::Colour col = juce::Colour::fromRGBA (150, 226, 255, 255);

    if (b > 0.02f)
    {
        juce::ColourGradient glow (col.withAlpha (0.50f * b), cx, cy, col.withAlpha (0.0f), cx + 12.0f, cy, true);
        glow.addColour (0.45, col.withAlpha (0.26f * b));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (24.0f, 24.0f).withCentre ({ cx, cy }));
    }

    g.setColour (col.withMultipliedBrightness (0.25f + 0.75f * b));
    g.fillEllipse (juce::Rectangle<float> (2.0f * kChanLedR, 2.0f * kChanLedR).withCentre ({ cx, cy }));

    if (b > 0.05f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.75f * b));
        g.fillEllipse (juce::Rectangle<float> (2.6f, 2.2f).withCentre ({ cx - 1.3f, cy - 1.5f }));
    }
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paintValueTexts (juce::Graphics& g) const
{
    g.setFont (makeFont (kValueFontH, true));

    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[i];
        const juce::String s = formatValue (kd, knobVals[(size_t) i]);
        const float cx = kCols[kd.col];
        const float vy = kValueY[kd.row];

        // text is centred on (cx, vy) inside a small horizontal box
        const juce::Rectangle<float> box (cx - 34.0f, vy - 8.0f, 68.0f, 16.0f);
        g.setColour (juce::Colour::fromRGBA (244, 238, 255, 255));
        g.drawFittedText (s, box.toNearestInt(), juce::Justification::centred, 1);
    }
}
