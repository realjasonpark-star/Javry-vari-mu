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
    g.setColour (juce::Colour::fromRGBA (4, 4, 12, 170));
    g.drawLine ({ a.translated (1.2f * k, 1.4f * k), b.translated (1.2f * k, 1.4f * k) }, kPtrW * k * 1.12f);

    // warm ivory pointer
    g.setColour (juce::Colour::fromRGBA (247, 244, 232, 255));
    g.drawLine ({ a, b }, kPtrW * k);

    // hub dot
    g.setColour (juce::Colour::fromRGBA (240, 236, 224, 255));
    g.fillEllipse (juce::Rectangle<float> (4.8f * k, 4.8f * k).withCentre (centre));
}

//==============================================================================
// ToggleLever
//==============================================================================
JavryVariMuAudioProcessorEditor::ToggleLever::ToggleLever (const juce::String& name,
                                                           juce::Colour ledColour,
                                                           float slotLocalY)
    : juce::Button (name), led (ledColour), slotY (slotLocalY)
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
    const float sy = slotY * k;                              // lever row in local px
    const float ly = kToggleLedTop * k;                      // LED centre in local px
    const bool on = getToggleState();

    // ---- chrome ball at the left (off) or right (on) end of the slot -------------------
    const float bx = cx + (on ? kBallDx : -kBallDx) * k;
    const float by = sy - kBallDy * k;
    const float rr = kBallR * k;
    const juce::Rectangle<float> ball (bx - rr, by - rr, 2.0f * rr, 2.0f * rr);

    // cast shadow
    g.setColour (juce::Colour::fromRGBA (2, 2, 8, 170));
    g.fillEllipse (ball.translated (0.8f * k, 1.4f * k));

    // chrome sphere (radial gradient, highlight upper-left)
    {
        juce::ColourGradient cg (juce::Colour::fromRGBA (244, 246, 254, 255),
                                 bx - 0.34f * rr, by - 0.38f * rr,
                                 juce::Colour::fromRGBA (48, 50, 62, 255),
                                 bx + 0.30f * rr, by + 0.48f * rr, true);
        cg.addColour (0.42, juce::Colour::fromRGBA (176, 180, 194, 255));
        cg.addColour (0.74, juce::Colour::fromRGBA (92, 94, 108, 255));
        g.setGradientFill (cg);
        g.fillEllipse (ball);
    }
    g.setColour (juce::Colour::fromRGBA (16, 16, 24, 190));
    g.drawEllipse (ball, 0.9f * k);
    // crisp specular dot
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillEllipse (juce::Rectangle<float> (0.34f * rr, 0.30f * rr)
                       .withCentre ({ bx - 0.34f * rr, by - 0.38f * rr }));

    // hover / press feedback: faint ring around the slot
    if (down || highlighted)
    {
        g.setColour (juce::Colour::fromRGBA (236, 228, 255, down ? 130 : 60));
        g.drawRoundedRectangle (juce::Rectangle<float> (41.0f * k, 15.0f * k).withCentre ({ cx, sy }),
                                7.5f * k, 1.1f * k);
    }

    // ---- LED ----------------------------------------------------------------------------
    const float lr = 5.6f * k;
    const juce::Rectangle<float> lens (cx - lr, ly - lr, 2.0f * lr, 2.0f * lr);
    if (on)
    {
        // soft glow
        juce::ColourGradient glow (led.withAlpha (0.62f), cx, ly, led.withAlpha (0.0f), cx + 14.0f * k, ly, true);
        glow.addColour (0.45, led.withAlpha (0.30f));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (28.0f * k, 28.0f * k).withCentre ({ cx, ly }));

        g.setColour (led.darker (0.12f).withAlpha (1.0f));
        g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (0.80f));
        g.fillEllipse (juce::Rectangle<float> (2.8f * k, 2.4f * k)
                           .withCentre ({ cx - 1.5f * k, ly - 1.6f * k }));
    }
    else
    {
        const juce::Colour dim = led.withSaturation (0.50f).withBrightness (0.32f);
        g.setColour (dim.withAlpha (0.55f));
        g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (0.30f));
        g.fillEllipse (juce::Rectangle<float> (2.6f * k, 2.0f * k)
                           .withCentre ({ cx - 1.4f * k, ly - 1.6f * k }));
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
        const float slotLocal = (td.slotY - td.ledY) + kToggleLedTop;
        toggles[(size_t) i] = std::make_unique<ToggleLever> (td.id, juce::Colour (td.ledArgb), slotLocal);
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
        static const char* rec[] = { "0.2 s", "0.4 s", "0.6 s", "4 s", "8 s" };   // matches the APVTS choice strings + plate labels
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
            repaintDesign (kMeterX0[ch] + 4.0f, kMeterY0 + 4.0f,
                           kMeterX1[ch] - kMeterX0[ch] - 8.0f, kMeterY1 - kMeterY0 - 4.0f);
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
            const float vy = kValueY[kd.row];
            repaintDesign (kd.cx - 38.0f, vy - 10.0f, 76.0f, 20.0f);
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
        knobs[(size_t) i]->setBounds (juce::roundToInt ((kd.cx - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt ((kd.cy - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt (kKnobBox * sc),
                                      juce::roundToInt (kKnobBox * sc));
    }

    for (int i = 0; i < 7; ++i)
    {
        const ToggleDef& td = kToggles[i];
        const float top = td.ledY - kToggleLedTop;
        const float h   = (td.slotY + kToggleBoxBottom) - top;
        toggles[(size_t) i]->setBounds (juce::roundToInt ((td.x - kToggleBoxW * 0.5f) * sc),
                                        juce::roundToInt (top * sc),
                                        juce::roundToInt (kToggleBoxW * sc),
                                        juce::roundToInt (h * sc));
    }
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paint (juce::Graphics& g)
{
    const float sc = designScale();

    juce::Graphics::ScopedSaveState saved (g);
    g.addTransform (juce::AffineTransform::scale (sc));

    g.setColour (juce::Colours::black);
    g.fillRect (0.0f, 0.0f, (float) kDesignWidth, (float) kDesignHeight);

    // photo-real dark-navy 2U faceplate (1408 x 704 native design grid, 2:1)
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (backgroundImage, 0, 0, kDesignWidth, kDesignHeight,
                 0, 0, backgroundImage.getWidth(), backgroundImage.getHeight());

    // live needles (over the meter faces, under the child knobs/toggles)
    paintNeedle (g, 0, needleDb[0]);
    paintNeedle (g, 1, needleDb[1]);

    // glass-cover sheen + bottom reflection lines over the needles
    paintGlassGloss (g);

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

    // tapered black needle: broad at the hub (kNeedleBase), fine at the tip (kNeedleTip)
    juce::Path needle;
    needle.startNewSubPath (px + nx * kNeedleBase, py + ny * kNeedleBase);
    needle.lineTo (px + dx * kNeedleLen + nx * kNeedleTip, py + dy * kNeedleLen + ny * kNeedleTip);
    needle.lineTo (px + dx * kNeedleLen - nx * kNeedleTip, py + dy * kNeedleLen - ny * kNeedleTip);
    needle.lineTo (px - nx * kNeedleBase, py - ny * kNeedleBase);
    needle.closeSubPath();

    // soft drop shadow (below / right offset, blurred) falling on the ivory dial
    {
        const juce::DropShadow shadow (juce::Colour::fromRGBA (26, 18, 9, 125), 2, juce::Point<int> (2, 1));
        shadow.drawForPath (g, needle);
    }

    // needle body
    g.setColour (juce::Colour::fromRGBA (24, 17, 11, 255));
    g.fillPath (needle);

    // faint centre sheen along the needle
    {
        const float s0 = 5.0f, s1 = kNeedleLen - 7.0f;
        g.setColour (juce::Colour::fromRGBA (84, 64, 40, 85));
        g.drawLine (px + dx * s0, py + dy * s0, px + dx * s1, py + dy * s1, 0.5f);
    }

    // glossy pivot cap (domed metal cap at the needle foot)
    g.setColour (juce::Colour::fromRGBA (18, 13, 7, 255));
    g.fillEllipse (juce::Rectangle<float> (8.6f, 8.6f).withCentre ({ px, py }));
    g.setColour (juce::Colour::fromRGBA (86, 64, 38, 255));
    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ px - 0.4f, py - 0.7f }));
    g.setColour (juce::Colour::fromRGBA (158, 126, 82, 200));
    g.fillEllipse (juce::Rectangle<float> (3.0f, 2.8f).withCentre ({ px - 0.7f, py - 1.1f }));
    g.setColour (juce::Colour::fromRGBA (240, 218, 174, 215));
    g.fillEllipse (juce::Rectangle<float> (1.2f, 1.2f).withCentre ({ px - 0.7f, py - 1.2f }));
}

//==============================================================================
float JavryVariMuAudioProcessorEditor::glossAlpha (float u) noexcept
{
    auto bump = [] (float x, float c, float s) noexcept { const float t = (x - c) / s; return std::exp (-t * t); };
    return 0.050f * bump (u, 0.355f, 0.048f) + 0.030f * bump (u, 0.405f, 0.012f)
         + 0.034f * bump (u, 0.745f, 0.032f) + 0.016f * bump (u, 0.775f, 0.010f);
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paintGlassGloss (juce::Graphics& g) const
{
    // Very subtle glass-cover overlay drawn OVER the needles: diagonal specular
    // reflection bands (u = 0.40 * x + 0.60 * y across the glass) + faint bottom
    // reflection lines.  Mirrors tools/build_panel.py draw_glass_gloss / _gloss_alpha.
    for (int ch = 0; ch < 2; ++ch)
    {
        const float x0 = kMeterX0[ch] + 0.6f, x1 = kMeterX1[ch] - 0.6f;
        const float y0 = kMeterY0 + 0.6f, y1 = kMeterY1 - 0.6f;
        const float w = x1 - x0, h = y1 - y0;

        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (juce::Rectangle<float> (x0, y0, w, h).toNearestInt());

        // diagonal specular sheen: gradient vector v with v / |v|^2 = (0.40 / w, 0.60 / h)
        const float ax = 0.40f / w, ay = 0.60f / h;
        const float n2 = ax * ax + ay * ay;
        const float vx = ax / n2, vy = ay / n2;

        juce::ColourGradient grad (juce::Colour::fromRGBA (251, 252, 255, 0), x0, y0,
                                   juce::Colour::fromRGBA (251, 252, 255, 0), x0 + vx, y0 + vy, false);
        for (int i = 1; i < 64; ++i)
        {
            const float u = (float) i / 64.0f;
            const float a = juce::jlimit (0.0f, 0.30f, glossAlpha (u));
            grad.addColour ((double) u, juce::Colour::fromRGBA (251, 252, 255, juce::roundToInt (a * 255.0f)));
        }
        g.setGradientFill (grad);
        g.fillRect (x0, y0, w, h);

        // faint bottom reflection lines just above the glass bottom edge
        const float lx0 = x0 + 10.0f, lx1 = x1 - 10.0f;
        for (int k = 0; k < 3; ++k)
        {
            const int a = (k == 1) ? 15 : 8;                      // 0.059 / 0.031
            g.setColour (juce::Colour::fromRGBA (251, 252, 255, a));
            g.fillRect (lx0, y1 - 5.2f + (float) k * 0.9f, lx1 - lx0, 0.95f);
        }
        g.setColour (juce::Colour::fromRGBA (251, 252, 255, 8));   // 0.032
        g.fillRect (lx0, y1 - 3.0f, lx1 - lx0, 0.7f);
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
        const float cx = kd.cx;
        const float vy = kValueY[kd.row];

        // text is centred on (cx, vy) inside a small horizontal box
        const juce::Rectangle<float> box (cx - 38.0f, vy - 9.0f, 76.0f, 18.0f);
        g.setColour (juce::Colour::fromRGBA (238, 236, 228, 255));
        g.drawFittedText (s, box.toNearestInt(), juce::Justification::centred, 1);
    }
}
