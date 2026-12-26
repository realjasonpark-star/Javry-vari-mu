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
    // CNC knob body is in the background photo; draw only the engraved silver
    // pointer (soft shadow + dark keyline + inlaid bright core + centre boss).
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

    auto strokeLine = [k] (juce::Point<float> p0, juce::Point<float> p1, float widthDesign)
    {
        juce::Path line;
        line.startNewSubPath (p0);
        line.lineTo (p1);
        juce::Path out;
        juce::PathStrokeType (widthDesign * k, juce::PathStrokeType::curved,
                              juce::PathStrokeType::rounded).createStrokedPath (out, line);
        return out;
    };

    // soft cast shadow under the engraved pointer
    {
        const juce::Path shPath = strokeLine (a.translated (1.2f * k, 1.6f * k),
                                              b.translated (1.2f * k, 1.6f * k), kPtrW + 0.6f);
        const juce::DropShadow shadow (juce::Colour::fromRGBA (5, 6, 11, 150),
                                       juce::jmax (1, juce::roundToInt (2.2f * k)),
                                       juce::Point<int> (juce::roundToInt (1.2f * k),
                                                         juce::roundToInt (1.6f * k)));
        shadow.drawForPath (g, shPath);
    }

    // dark keyline around the inlaid silver line
    g.setColour (juce::Colour::fromRGBA (22, 24, 32, 215));
    g.fillPath (strokeLine (a, b, kPtrW + 1.9f));

    // bright silver core
    g.setColour (juce::Colour::fromRGBA (232, 235, 243, 255));
    g.fillPath (strokeLine (a, b, kPtrW));

    // inner white highlight (slightly upper-left of the core)
    g.setColour (juce::Colour::fromRGBA (255, 255, 255, 240));
    g.fillPath (strokeLine (a.translated (-0.35f * k, -0.5f * k),
                            b.translated (-0.35f * k, -0.5f * k), kPtrW * 0.52f));

    // centre boss
    g.setColour (juce::Colour::fromRGBA (250, 250, 252, 255));
    g.fillEllipse (juce::Rectangle<float> (6.0f * k, 6.0f * k).withCentre (centre));
    g.setColour (juce::Colour::fromRGBA (188, 192, 204, 255));
    g.fillEllipse (juce::Rectangle<float> (2.7f * k, 2.7f * k).withCentre (centre));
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

    // soft cast shadow on the plate
    {
        juce::Path ballPath;
        ballPath.addEllipse (ball);
        const juce::DropShadow shadow (juce::Colour::fromRGBA (2, 2, 8, 185),
                                       juce::jmax (1, juce::roundToInt (2.4f * k)),
                                       juce::Point<int> (juce::roundToInt (0.6f * k),
                                                         juce::roundToInt (1.0f * k)));
        shadow.drawForPath (g, ballPath);
    }

    // chrome sphere (radial gradient, highlight upper-left: matches the preview ball_patch)
    {
        juce::ColourGradient cg (juce::Colour::fromRGBA (247, 249, 255, 255),
                                 bx - 0.32f * rr, by - 0.36f * rr,
                                 juce::Colour::fromRGBA (42, 44, 58, 255),
                                 bx + 0.34f * rr, by + 0.46f * rr, true);
        cg.addColour (0.34, juce::Colour::fromRGBA (196, 200, 214, 255));
        cg.addColour (0.68, juce::Colour::fromRGBA (104, 108, 124, 255));
        g.setGradientFill (cg);
        g.fillEllipse (ball);
    }
    g.setColour (juce::Colour::fromRGBA (12, 13, 19, 200));
    g.drawEllipse (ball, 0.9f * k);
    // crisp specular dot
    g.setColour (juce::Colours::white.withAlpha (0.88f));
    g.fillEllipse (juce::Rectangle<float> (0.40f * rr, 0.34f * rr)
                       .withCentre ({ bx - 0.32f * rr, by - 0.36f * rr }));

    // hover / press feedback: faint ring around the slot
    if (down || highlighted)
    {
        g.setColour (juce::Colour::fromRGBA (236, 228, 255, down ? 130 : 60));
        g.drawRoundedRectangle (juce::Rectangle<float> (72.0f * k, 34.0f * k).withCentre ({ cx, sy }),
                                13.0f * k, 1.2f * k);
    }

    // ---- LED ----------------------------------------------------------------------------
    const float lr = kLedR * k;
    const juce::Rectangle<float> lens (cx - lr, ly - lr, 2.0f * lr, 2.0f * lr);
    if (on)
    {
        // soft glow (radius 17 design px, gaussian-like falloff)
        const float gr = kLedGlowR * k;
        juce::ColourGradient glow (led.withAlpha (0.62f), cx, ly, led.withAlpha (0.0f), cx + gr, ly, true);
        glow.addColour (0.45, led.withAlpha (0.30f));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (2.0f * gr, 2.0f * gr).withCentre ({ cx, ly }));

        g.setColour (juce::Colour::fromRGBA (juce::roundToInt (led.getRed() * 0.9f + 25.0f),
                                             juce::roundToInt (led.getGreen() * 0.9f + 25.0f),
                                             juce::roundToInt (led.getBlue() * 0.9f + 25.0f), 235));
        g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (215.0f / 255.0f));
        g.fillEllipse (juce::Rectangle<float> (5.0f * k, 4.6f * k)
                           .withCentre ({ cx - 1.9f * k, ly - 2.9f * k }));
    }
    else
    {
        g.setColour (juce::Colour::fromRGBA (juce::roundToInt (led.getRed() * 0.22f + 20.0f),
                                             juce::roundToInt (led.getGreen() * 0.22f + 20.0f),
                                             juce::roundToInt (led.getBlue() * 0.22f + 20.0f), 130));
        g.fillEllipse (lens);
        g.setColour (juce::Colours::white.withAlpha (130.0f / 255.0f));
        g.fillEllipse (juce::Rectangle<float> (5.0f * k, 4.6f * k)
                           .withCentre ({ cx - 1.9f * k, ly - 2.9f * k }));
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
        const KnobDef& kd = kKnobs[(size_t) i];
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
        else  // Mid Output / Side Output
        {
            ks.setRange (-12.0, 24.0, 0.1);
            ks.setDoubleClickReturnValue (true, 0.0);
        }

        addAndMakeVisible (ks);
        knobAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            apvts, kd.id, ks);
    }

    // ---- four toggles ------------------------------------------------------------------
    for (int i = 0; i < 4; ++i)
    {
        const ToggleDef& td = kToggles[(size_t) i];
        const float slotLocal = (td.slotY - td.ledY) + kToggleLedTop;
        toggles[(size_t) i] = std::make_unique<ToggleLever> (td.id, juce::Colour (td.ledArgb), slotLocal);
        addAndMakeVisible (*toggles[(size_t) i]);
        toggleAttachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
            apvts, td.id, *toggles[(size_t) i]);
    }

    // ---- resizable with locked aspect ratio (1660 : 704, the v1.2 spacious faceplate) ---
    aspectConstrainer = std::make_unique<juce::ComponentBoundsConstrainer>();
    aspectConstrainer->setFixedAspectRatio ((double) kDesignWidth / (double) kDesignHeight);
    setConstrainer (aspectConstrainer.get());
    setResizable (true, true);
    setResizeLimits (566, 240, 2490, 1056);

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

    // ---- needles: left = Mid GR, right = Side GR (pure gain reduction) ------------------
    float gr[2] = { processorRef.getMeterGrDb (0), processorRef.getMeterGrDb (1) };
    for (int ch = 0; ch < 2; ++ch)
    {
        const float v = juce::jlimit (0.0f, 16.0f, gr[ch]);
        needleDb[(size_t) ch] = v;
        if (firstTick || std::abs (v - needlePainted[(size_t) ch]) > 0.002f)
        {
            needlePainted[(size_t) ch] = v;
            repaintDesign (kMeterTileX0[ch] - 2.0f, kMeterTileY0 - 2.0f,
                           kMeterTileW[ch] + 4.0f, kMeterTileH + 4.0f);
        }
    }

    // ---- knob value read-outs -----------------------------------------------------------
    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[(size_t) i];
        const float v = apvts.getRawParameterValue (kd.id)->load (std::memory_order_relaxed);
        if (firstTick || std::abs (v - knobValsPainted[(size_t) i]) > 1.0e-4f)
        {
            knobValsPainted[(size_t) i] = v;
            knobVals[(size_t) i] = v;
            const float vy = kValueY[kd.row];
            repaintDesign (kd.cx - 62.0f, vy - 13.0f, 124.0f, 26.0f);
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
        const KnobDef& kd = kKnobs[(size_t) i];
        knobs[(size_t) i]->setBounds (juce::roundToInt ((kd.cx - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt ((kd.cy - kKnobBox * 0.5f) * sc),
                                      juce::roundToInt (kKnobBox * sc),
                                      juce::roundToInt (kKnobBox * sc));
    }

    for (int i = 0; i < 4; ++i)
    {
        const ToggleDef& td = kToggles[(size_t) i];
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

    // photo-real dark-navy brushed-steel faceplate (1660 x 704 native design grid, v1.2)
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
    // tapered black needle (final design-px geometry = source meter x 0.70 tile scale)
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

    // soft drop shadow (below / right offset, blurred) falling on the ivory dial
    {
        const juce::DropShadow shadow (juce::Colour::fromRGBA (26, 18, 9, 125), 3, juce::Point<int> (1, 1));
        shadow.drawForPath (g, needle);
    }

    // needle body
    g.setColour (juce::Colour::fromRGBA (24, 17, 11, 255));
    g.fillPath (needle);

    // faint centre sheen along the needle
    {
        const float s0 = 3.5f, s1 = 92.96f;
        g.setColour (juce::Colour::fromRGBA (84, 64, 40, 85));
        g.drawLine (px + dx * s0, py + dy * s0, px + dx * s1, py + dy * s1, 0.35f);
    }

    // glossy pivot cap (domed metal cap at the needle foot, 0.70 scale)
    g.setColour (juce::Colour::fromRGBA (18, 13, 7, 255));
    g.fillEllipse (juce::Rectangle<float> (6.02f, 6.02f).withCentre ({ px, py }));
    g.setColour (juce::Colour::fromRGBA (86, 64, 38, 255));
    g.fillEllipse (juce::Rectangle<float> (4.20f, 4.20f).withCentre ({ px - 0.28f, py - 0.49f }));
    g.setColour (juce::Colour::fromRGBA (158, 126, 82, 200));
    g.fillEllipse (juce::Rectangle<float> (2.10f, 1.96f).withCentre ({ px - 0.49f, py - 0.77f }));
    g.setColour (juce::Colour::fromRGBA (240, 218, 174, 215));
    g.fillEllipse (juce::Rectangle<float> (0.84f, 0.84f).withCentre ({ px - 0.49f, py - 0.84f }));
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
    // reflection lines.  Mirrors tools/build_panel.py draw_glass_gloss.
    for (int ch = 0; ch < 2; ++ch)
    {
        const float x0 = kMeterGlassX0[ch] + 0.42f, x1 = kMeterGlassX1[ch] - 0.42f;
        const float y0 = kMeterGlassY0 + 0.42f, y1 = kMeterGlassY1 - 0.42f;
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
        const float lx0 = x0 + 7.0f, lx1 = x1 - 7.0f;
        g.setColour (juce::Colour::fromRGBA (251, 252, 255, 15));
        g.fillRect (lx0, y1 - 3.70f, lx1 - lx0, 0.66f);
        g.setColour (juce::Colour::fromRGBA (251, 252, 255, 8));
        g.fillRect (lx0, y1 - 2.15f, lx1 - lx0, 0.52f);
        g.setColour (juce::Colour::fromRGBA (251, 252, 255, 4));
        g.fillRect (lx0 + 6.0f, y1 - 1.30f, lx1 - lx0 - 12.0f, 0.45f);
    }
}

//==============================================================================
void JavryVariMuAudioProcessorEditor::paintValueTexts (juce::Graphics& g) const
{
    g.setFont (makeFont (kValueFontH, true));

    for (int i = 0; i < 10; ++i)
    {
        const KnobDef& kd = kKnobs[(size_t) i];
        const juce::String s = formatValue (kd, knobVals[(size_t) i]);
        const float cx = kd.cx;
        const float vy = kValueY[kd.row];

        // text is centred on (cx, vy) inside a small horizontal box
        const juce::Rectangle<float> box (cx - 60.0f, vy - 12.0f, 120.0f, 24.0f);
        g.setColour (juce::Colour::fromRGBA (241, 241, 247, 255));
        g.drawFittedText (s, box.toNearestInt(), juce::Justification::centred, 1);
    }
}
